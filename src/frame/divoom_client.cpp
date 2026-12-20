#include "frame/divoom_client.h"

#include <ArduinoJson.h>
#include <esp_log.h>

#include "core/config.h"
#include "frame/layout.h"
#include "net/http_json.h"

namespace {

const char *TAG = "frame";

String simple_command(const char *command) {
    JsonDocument doc;
    doc["Command"] = command;
    String out;
    serializeJson(doc, out);
    return out;
}

} // namespace

bool frame_ping(String *out_body) {
    return frame_command(simple_command("Channel/GetClockInfo"), out_body);
}

int32_t frame_get_clock_id() {
    String body;
    if (!frame_command(simple_command("Channel/GetClockInfo"), &body)) {
        return -1;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        return -1;
    }
    return doc["ClockId"] | -1;
}

bool frame_set_brightness(uint8_t pct_0_100) {
    JsonDocument doc;
    doc["Command"] = "Channel/SetBrightness";
    doc["Brightness"] = constrain(pct_0_100, 0, 100);
    String out;
    serializeJson(doc, out);
    return frame_command(out);
}

bool frame_screen(bool on) {
    JsonDocument doc;
    doc["Command"] = "Channel/OnOffScreen";
    doc["OnOff"] = on ? 1 : 0;
    String out;
    serializeJson(doc, out);
    return frame_command(out);
}

bool frame_install_layout(const RoomState &state) {
    String payload = layout_build(state);
    ESP_LOGI(TAG, "instalando layout (%u bytes)", (unsigned)payload.length());
    return frame_command(payload);
}

bool frame_patch_text(const RoomState &state) {
    return frame_command(layout_text_patch(state));
}

bool frame_exit_custom() {
    return frame_command(simple_command("Device/ExitCustomControlMode"));
}

// --------------------------------------------------------------------
// SIN VERIFICAR
// --------------------------------------------------------------------
// Channel/SetRGBInfo: los parametros de abajo estan documentados para el
// Times GATE, no para el Times FRAME. SelectLightIndex 1 = luz de borde,
// 2 = luz trasera; LightList es un arreglo de 3 enteros donde la posicion
// del efecto depende de SelectLightIndex. Como aplicar un color RGB
// arbitrario (en vez de un indice de efecto) no esta documentado en
// ningun lado que haya encontrado.
//
// Antes de confiar en esto: configurar el color a mano desde la app de
// Divoom y leer Channel/GetAllConf para ver que estructura devuelve el
// aparato. Eso dira la forma real del payload.
bool frame_set_leds(uint8_t r, uint8_t g, uint8_t b) {
    char hex[8];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", r, g, b);

    JsonDocument doc;
    doc["Command"] = "Channel/SetRGBInfo";
    doc["SelectLightIndex"] = 1; // borde
    doc["RGBColor"] = hex;       // nombre del campo: ADIVINADO

    String out;
    serializeJson(doc, out);

    bool ok = frame_command(out);
    if (!ok) {
        ESP_LOGW(TAG, "SetRGBInfo rechazado (se esperaba: payload sin verificar)");
    }
    return ok;
}
