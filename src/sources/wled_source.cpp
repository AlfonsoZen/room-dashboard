#include "sources/wled_source.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_log.h>

#include "core/config.h"
#include "net/http_json.h"

namespace {
const char *TAG = "wled";
}

Scene scene_from_rgb(bool on, uint8_t r, uint8_t g, uint8_t b) {
    if (!on) {
        return Scene::OFF;
    }

    const int max_c = max(r, max(g, b));
    if (max_c < 16) {
        return Scene::OFF; // encendido pero practicamente negro
    }

    // Clasificacion deliberadamente burda: solo hay cinco escenas, y cada
    // una es un JPG distinto en el marco. Afinar contra el resultado real
    // antes de meter conversion a HSV.
    if (r > g * 2 && r > b * 2) {
        return Scene::RED;
    }
    if (b >= r) {
        return Scene::COOL;
    }
    return Scene::WARM;
}

bool wled_poll(RoomState *state) {
    String body;
    if (!http_json(WLED_HOST, WLED_PORT, WLED_STATE_PATH, "GET", String(), &body)) {
        state->wled_reachable = false;
        state->wled_failures++;
        ESP_LOGW(TAG, "WLED no responde (%u fallos seguidos)", (unsigned)state->wled_failures);
        return false;
    }

    // El /json/state completo de WLED con un solo segmento ronda los 700B.
    // 2KB deja margen para cuando se adopte la topologia de 3 segmentos.
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, body);
    if (err) {
        state->wled_reachable = false;
        state->wled_failures++;
        ESP_LOGW(TAG, "JSON invalido de WLED: %s", err.c_str());
        return false;
    }

    state->wled_reachable = true;
    state->wled_failures = 0;
    state->lights_on = doc["on"] | false;
    state->brightness = doc["bri"] | 0;

    // Lee el segmento central (ver WLED_MAIN_SEGMENT en config.h para el
    // porque). Si el indice no existe, col queda nulo y se conserva el
    // ultimo color conocido en vez de saltar a negro.
    JsonArrayConst col = doc["seg"][WLED_MAIN_SEGMENT]["col"][0];
    if (col.size() >= 3) {
        state->r = col[0] | 0;
        state->g = col[1] | 0;
        state->b = col[2] | 0;
    }

    state->scene = scene_from_rgb(state->lights_on, state->r, state->g, state->b);
    return true;
}
