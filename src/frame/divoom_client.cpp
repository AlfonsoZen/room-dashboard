#include "frame/divoom_client.h"

#include <ArduinoJson.h>
#include <esp_log.h>

#include "core/config.h"
#include "core/log_tail.h"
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
    RD_LOGI(TAG, "instalando layout (%u bytes)", (unsigned)payload.length());
    return frame_command(payload);
}

bool frame_patch_text(const RoomState &state) {
    return frame_command(layout_text_patch(state));
}

bool frame_exit_custom() {
    return frame_command(simple_command("Device/ExitCustomControlMode"));
}

// --------------------------------------------------------------------
// Ambient light: los 26 LEDs RGB
// --------------------------------------------------------------------
// El comando correcto es Channel/SetAmbientLight. Channel/SetRGBInfo, que
// es lo que documenta la comunidad para el Times Gate, NO existe en el
// Frame: devuelve el error de comando desconocido.
//
// Como se encontro: el marco distingue "comando desconocido" (ReturnCode 1
// con ReturnMessage "Only accept JSON parameters" y SIN eco del Command) de
// "comando valido" (ReturnCode 0 CON eco). Ese contraste sirve de oraculo
// para barrer el espacio de nombres a ciegas, que es como aparecio
// Channel/GetAmbientLight y su payload:
//   {"Brightness":100,"ColorCycle":0,"EqOnOff":1,"Color":"#4131d6","SelectEffect":0}

namespace {

bool set_ambient(const char *hex, uint8_t brightness, bool eq_on) {
    JsonDocument doc;
    doc["Command"] = "Channel/SetAmbientLight";
    doc["Color"] = hex;
    doc["Brightness"] = constrain(brightness, 0, 100);
    doc["EqOnOff"] = eq_on ? 1 : 0;
    doc["ColorCycle"] = 0;
    doc["SelectEffect"] = eq_on ? AMBIENT_EFFECT_MUSIC : AMBIENT_EFFECT;

    String out;
    serializeJson(doc, out);
    return frame_command(out);
}

} // namespace

bool frame_set_ambient_light(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness_0_100,
                             bool eq_on) {
    char hex[8];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", r, g, b);
    // eq_on = false: un color fijo que espeja las tiras. true solo en modo
    // Musica: ahi se quiere que sigan al microfono.
    return set_ambient(hex, brightness_0_100, eq_on);
}

bool frame_ambient_off() {
    return set_ambient("#000000", 0, false);
}
