#include "sources/wled_source.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>
#include <esp_log.h>

#include "core/config.h"
#include "core/log_tail.h"
#include "net/http_json.h"

namespace {

const char *TAG = "wled";

// Cache de nombres de preset, indexado por id (1-based, de ahi el +1).
char g_preset_names[WLED_MAX_PRESETS + 1][WLED_PRESET_NAME_LEN] = {};

} // namespace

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

const char *color_name(bool on, uint8_t r, uint8_t g, uint8_t b) {
    if (!on) {
        return "apagadas";
    }

    const uint8_t mx = max(r, max(g, b));
    const uint8_t mn = min(r, min(g, b));
    const int delta = (int)mx - (int)mn;

    if (mx < 16) {
        return "negro";
    }
    // Saturacion baja = sin matiz dominante. Separar blanco de gris por
    // valor evita llamarle "blanco" a un gris medio.
    if (delta * 255 < mx * 30) {
        return (mx > 190) ? "blanco" : "gris";
    }

    // Matiz en grados, sin punto flotante: 60 grados por sector.
    int h;
    if (mx == r) {
        h = 60 * ((int)g - (int)b) / delta;
    } else if (mx == g) {
        h = 120 + 60 * ((int)b - (int)r) / delta;
    } else {
        h = 240 + 60 * ((int)r - (int)g) / delta;
    }
    if (h < 0) {
        h += 360;
    }

    if (h < 12)  return "rojo";
    if (h < 38)  return "naranja";
    if (h < 50)  return "ambar";
    if (h < 70)  return "amarillo";
    if (h < 160) return "verde";
    if (h < 195) return "cian";
    if (h < 250) return "azul";
    // El morado llega hasta 310 y no hasta 290: el color que el usuario
    // llama "morado" y usa a diario es el #FF00FF del selector rapido de
    // WLED, que cae en 300 grados. Con el corte en 290 salia "magenta", no
    // habia arte para ese nombre, y el marco no dibujaba NADA.
    if (h < 310) return "morado";
    if (h < 340) return "magenta";
    return "rojo";
}

void color_hex_scaled(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness, char *out) {
    // Piso de 24: con el brillo muy bajo el cuadro se volveria negro y se
    // leeria como "apagado" en vez de "encendido tenue".
    const uint16_t bri = (brightness < 24) ? 24 : brightness;
    snprintf(out, 8, "#%02X%02X%02X",
             (unsigned)((r * bri) / 255), (unsigned)((g * bri) / 255),
             (unsigned)((b * bri) / 255));
}

bool wled_poll(RoomState *state) {
    String body;
    if (!http_json(WLED_HOST, WLED_PORT, WLED_STATE_PATH, "GET", String(), &body)) {
        state->wled_reachable = false;
        state->wled_failures++;
        RD_LOGW(TAG, "WLED no responde (%u fallos)", (unsigned)state->wled_failures);
        return false;
    }

    // El /json/state completo de WLED con un solo segmento ronda los 700B.
    // 2KB deja margen para cuando se adopte la topologia de 3 segmentos.
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, body);
    if (err) {
        state->wled_reachable = false;
        state->wled_failures++;
        RD_LOGW(TAG, "JSON invalido de WLED: %s", err.c_str());
        return false;
    }

    state->wled_reachable = true;
    state->wled_failures = 0;
    state->lights_on = doc["on"] | false;
    state->brightness = doc["bri"] | 0;

    // Lee el segmento central (ver WLED_MAIN_SEGMENT en config.h para el
    // porque).
    //
    // VERIFICADO el 2026-12-19: los 4 presets guardados ("Two Dots",
    // "Breathe", "Aurora", "Colorwaves") son de UN SOLO segmento (0->240),
    // asi que aplicar cualquiera COLAPSA la topologia de 3 y seg[1] deja de
    // existir. Sin este fallback, el marco se quedaba mostrando el ultimo
    // color conocido -- no crasheaba, pero mentia.
    JsonObjectConst seg = doc["seg"][WLED_MAIN_SEGMENT];
    JsonArrayConst col = seg["col"][0];
    if (col.isNull() || col.size() < 3) {
        seg = doc["seg"][0];
        col = seg["col"][0];
        ESP_LOGD(TAG, "seg[%d] no existe (preset de 1 segmento), usando seg[0]",
                 WLED_MAIN_SEGMENT);
    }

    if (col.size() >= 3) {
        state->r = col[0] | 0;
        state->g = col[1] | 0;
        state->b = col[2] | 0;
    }

    // Mismo segmento que el color: si el Pomodoro toma las centrales, el
    // marco vuelve al color fijo aunque los laterales sigan con la musica.
    state->music_mode = state->lights_on && ((seg["fx"] | -1) == WLED_MUSIC_FX);

    // ps = -1 cuando no hay preset activo. Tambien puede venir como 0.
    int16_t ps = doc["ps"] | -1;
    state->preset_id = (ps > 0) ? ps : -1;

    state->scene = scene_from_rgb(state->lights_on, state->r, state->g, state->b);
    return true;
}

int wled_fetch_preset_names() {
    String body;
    if (!http_json(WLED_HOST, WLED_PORT, "/presets.json", "GET", String(), &body)) {
        RD_LOGW(TAG, "no se pudieron leer los presets");
        return 0;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        RD_LOGW(TAG, "presets.json invalido");
        return 0;
    }

    int found = 0;
    for (JsonPairConst kv : doc.as<JsonObjectConst>()) {
        const int id = atoi(kv.key().c_str());
        if (id < 1 || id > WLED_MAX_PRESETS) {
            continue;
        }
        const char *name = kv.value()["n"] | "";
        if (name[0] == '\0') {
            continue;
        }
        strncpy(g_preset_names[id], name, WLED_PRESET_NAME_LEN - 1);
        g_preset_names[id][WLED_PRESET_NAME_LEN - 1] = '\0';
        found++;
        RD_LOGI(TAG, "preset %d = '%s'", id, g_preset_names[id]);
    }
    return found;
}

const char *wled_preset_name(int16_t id) {
    if (id < 1 || id > WLED_MAX_PRESETS || g_preset_names[id][0] == '\0') {
        return nullptr;
    }
    return g_preset_names[id];
}
