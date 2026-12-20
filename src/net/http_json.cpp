#include "net/http_json.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <esp_log.h>

#include "core/config.h"
#include "core/log_tail.h"

namespace {
const char *TAG = "http_json";
}

bool http_json(const char *host,
               uint16_t port,
               const char *path,
               const char *method,
               const String &body,
               String *out_body) {
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    String url = String("http://") + host + ":" + String(port) + path;

    for (int attempt = 0; attempt <= HTTP_MAX_RETRIES; attempt++) {
        if (attempt > 0) {
            vTaskDelay(pdMS_TO_TICKS(HTTP_RETRY_BACKOFF_MS * attempt));
        }

        HTTPClient http;
        http.setTimeout(HTTP_TIMEOUT_MS);
        http.setConnectTimeout(HTTP_TIMEOUT_MS);

        if (!http.begin(url)) {
            RD_LOGW(TAG, "begin() fallo para %s", url.c_str());
            continue;
        }

        http.addHeader("Content-Type", "application/json");

        // sendRequest acepta el body incluso con metodo GET, que es lo que
        // el marco exige. No usar http.GET(), que no manda cuerpo.
        int code = body.length() > 0 ? http.sendRequest(method, body)
                                     : http.sendRequest(method);

        if (code >= 200 && code < 300) {
            if (out_body != nullptr) {
                *out_body = http.getString();
            }
            http.end();
            return true;
        }

        RD_LOGW(TAG, "%s %s -> HTTP %d (intento %d)", method, url.c_str(), code, attempt + 1);
        http.end();
    }

    return false;
}

bool frame_command(const String &json, String *out_body) {
    String body;
    if (!http_json(FRAME_HOST, FRAME_PORT, FRAME_PATH, "GET", json, &body)) {
        return false;
    }

    if (out_body != nullptr) {
        *out_body = body;
    }

    // Ver el comentario en el header: el 2xx no basta. El marco responde con
    // tabuladores y saltos de linea, asi que no sirve buscar la subcadena
    // "ReturnCode":0 a mano -- hay que parsear.
    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        RD_LOGW(TAG, "respuesta del marco no es JSON valido");
        return false;
    }

    int rc = doc["ReturnCode"] | -1;
    if (rc != 0) {
        RD_LOGW(TAG, "el marco rechazo el comando: ReturnCode=%d", rc);
        return false;
    }
    return true;
}
