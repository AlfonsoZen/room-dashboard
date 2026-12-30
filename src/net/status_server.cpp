#include "net/status_server.h"

#include <ArduinoJson.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_log.h>

#include "core/config.h"
#include "core/log_tail.h"
#include "frame/greetings.h"
#include "sources/wled_source.h"
#include "net/ota.h"

namespace {

const char *TAG = "status";
WebServer g_server(STATUS_PORT);
RoomState (*g_provider)() = nullptr;

const char *scene_name(Scene s) {
    switch (s) {
        case Scene::OFF:   return "OFF";
        case Scene::WARM:  return "WARM";
        case Scene::COOL:  return "COOL";
        case Scene::RED:   return "RED";
        case Scene::FOCUS: return "FOCUS";
        default:           return "UNKNOWN";
    }
}

void handle_root() {
    if (g_provider == nullptr) {
        g_server.send(503, "application/json", "{\"error\":\"sin proveedor de estado\"}");
        return;
    }

    const RoomState s = g_provider();

    JsonDocument doc;
    doc["firmware"] = __DATE__ " " __TIME__;
    doc["hostname"] = NET_HOSTNAME;
    doc["ip"] = WiFi.localIP().toString();
    doc["uptime_s"] = s.uptime_s;
    doc["wifi_rssi"] = s.wifi_rssi;
    doc["free_heap"] = s.free_heap;

    JsonObject wled = doc["wled"].to<JsonObject>();
    wled["host"] = WLED_HOST;
    wled["segment"] = WLED_MAIN_SEGMENT;
    wled["reachable"] = s.wled_reachable;
    wled["failures"] = s.wled_failures;
    wled["lights_on"] = s.lights_on;
    wled["brightness"] = s.brightness;
    wled["music_mode"] = s.music_mode;
    JsonArray col = wled["color"].to<JsonArray>();
    col.add(s.r);
    col.add(s.g);
    col.add(s.b);
    // El nombre que de verdad se pinta en el marco. `scene` de mas abajo es
    // la clasificacion de 5 cubos, que solo sirve para elegir la imagen de
    // fondo pre-horneada.
    wled["color_name"] = color_name(s.lights_on, s.r, s.g, s.b);
    // Mismo criterio que layout.cpp: apagadas -> gris, no el color escalado
    // a casi negro. Si aqui se calculara distinto, el endpoint mentiria
    // sobre lo que hay en la pantalla.
    char hex[8];
    if (s.lights_on) {
        color_hex_scaled(s.r, s.g, s.b, s.brightness, hex);
    } else {
        snprintf(hex, sizeof(hex), "%s", COLOR_OFF);
    }
    wled["swatch_hex"] = hex;
    wled["preset_id"] = s.preset_id;
    const char *pname = wled_preset_name(s.preset_id);
    wled["preset_name"] = pname ? pname : "";

    JsonObject frame = doc["frame"].to<JsonObject>();
    frame["host"] = FRAME_HOST;
    frame["reachable"] = s.frame_reachable;
    frame["clock_id"] = s.frame_clock_id;
    frame["override_active"] = s.override_active;
    frame["override_left_s"] = s.override_left_s;

    doc["scene"] = scene_name(s.scene);
    doc["greeting"] = greeting_current();

    JsonArray log = doc["log"].to<JsonArray>();
    for (size_t i = 0; i < LOG_TAIL_LINES; i++) {
        log.add(log_tail_line(i));
    }

    String out;
    serializeJson(doc, out);
    g_server.send(200, "application/json", out);
}

// ---------------------------------------------------------------------
// Cambiar el saludo sin esperar la rotacion
// ---------------------------------------------------------------------
// Acepta GET ademas de POST a proposito: la gracia es poder tocarlo desde
// el navegador del celular con un toque. Es un aparato de LAN sin enlaces
// hacia el, asi que el riesgo clasico de "GET con efectos" no aplica.
//
//   http://<ip>/greeting              -> uno aleatorio distinto al actual
//   http://<ip>/greeting?text=Hola    -> uno escrito a mano, que se queda
//   http://<ip>/greeting?text=        -> reanuda la rotacion automatica

void handle_greeting() {
    if (g_server.hasArg("text")) {
        const String t = g_server.arg("text");
        greeting_set_custom(t.c_str());
        RD_LOGI(TAG, "saludo fijo: \"%s\"", greeting_current());
    } else {
        // Quita cualquier saludo fijo y elige otro del pool.
        greeting_set_custom(nullptr);
        greeting_pick();
        RD_LOGI(TAG, "saludo -> \"%s\"", greeting_current());
    }

    JsonDocument doc;
    doc["greeting"] = greeting_current();
    doc["custom"] = greeting_is_custom();
    String out;
    serializeJson(doc, out);
    g_server.send(200, "application/json", out);
}

// ---------------------------------------------------------------------
// Subida de firmware por HTTP POST
// ---------------------------------------------------------------------
// ArduinoOTA (espota) NO funciona desde WSL2: el protocolo le pide al ESP32
// que se conecte de vuelta al host, y esa conexion entrante choca con el
// Firewall de Windows (verificado el 2026-12-19: "Authenticating...OK"
// seguido de "No response from device", con el firewall activo en los tres
// perfiles y sin regla para python).
//
// Esta ruta invierte la direccion: el ESP32 es el servidor y recibe el
// binario. No hay conexion entrante al host, asi que funciona desde WSL,
// desde Windows y hasta desde el celular:
//
//     curl -u ota:$OTA_PASSWORD -F "firmware=@.pio/build/esp32dev/firmware.bin" \
//          http://192.168.0.44/update

bool g_upload_authorized = false;

void handle_update_result() {
    if (!g_upload_authorized) {
        g_server.send(401, "application/json", "{\"error\":\"no autorizado\"}");
        return;
    }

    const bool failed = Update.hasError();
    g_server.sendHeader("Connection", "close");
    g_server.send(failed ? 500 : 200, "application/json",
                  failed ? "{\"ok\":false}" : "{\"ok\":true,\"reiniciando\":true}");

    if (!failed) {
        RD_LOGW(TAG, "firmware nuevo escrito, reiniciando");
        delay(400);
        ESP.restart();
    } else {
        ota_set_in_progress(false);
    }
}

void handle_update_upload() {
    HTTPUpload &up = g_server.upload();

    switch (up.status) {
        case UPLOAD_FILE_START:
            // La autenticacion se verifica aqui y no solo en el handler de
            // resultado: para cuando ese corre, el binario ya se escribio.
            g_upload_authorized = g_server.authenticate("ota", OTA_PASSWORD);
            if (!g_upload_authorized) {
                RD_LOGW(TAG, "subida rechazada: credenciales invalidas");
                return;
            }
            ota_set_in_progress(true);
            RD_LOGW(TAG, "recibiendo firmware, dashboard en pausa");
            if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                RD_LOGE(TAG, "Update.begin fallo");
            }
            break;

        case UPLOAD_FILE_WRITE:
            if (!g_upload_authorized) return;
            if (Update.write(up.buf, up.currentSize) != up.currentSize) {
                RD_LOGE(TAG, "Update.write incompleto");
            }
            break;

        case UPLOAD_FILE_END:
            if (!g_upload_authorized) return;
            if (Update.end(true)) {
                RD_LOGI(TAG, "%u bytes recibidos y verificados", (unsigned)up.totalSize);
            } else {
                RD_LOGE(TAG, "Update.end fallo (error %u)", (unsigned)Update.getError());
            }
            break;

        default:
            // UPLOAD_FILE_ABORTED y cualquier estado futuro.
            if (g_upload_authorized) {
                Update.abort();
                ota_set_in_progress(false);
                RD_LOGW(TAG, "subida abortada");
            }
            break;
    }
}

} // namespace

void status_server_begin(RoomState (*provider)()) {
    g_provider = provider;
    g_server.on("/", handle_root);
    g_server.on("/update", HTTP_POST, handle_update_result, handle_update_upload);
    g_server.on("/greeting", HTTP_GET, handle_greeting);
    g_server.on("/greeting", HTTP_POST, handle_greeting);
    g_server.onNotFound([]() {
        g_server.send(404, "application/json",
                      "{\"error\":\"existen / , /greeting y POST /update\"}");
    });
    g_server.begin();
    RD_LOGI(TAG, "estado en http://%s:%d/ (+ POST /update)",
             WiFi.localIP().toString().c_str(), STATUS_PORT);
}

void status_server_handle() {
    g_server.handleClient();
}
