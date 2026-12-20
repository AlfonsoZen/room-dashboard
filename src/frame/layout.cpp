#include "frame/layout.h"

#include <ArduinoJson.h>

#include "core/config.h"

namespace {

const char *scene_label(Scene s) {
    switch (s) {
        case Scene::OFF:   return "Apagado";
        case Scene::WARM:  return "Calido";
        case Scene::COOL:  return "Frio";
        case Scene::RED:   return "Rojo";
        case Scene::FOCUS: return "Focus";
        default:           return "?";
    }
}

// Agrega un elemento de texto con la geometria comun.
void add_text(JsonArray list, int id, int y, int font_size, const char *color, const char *msg) {
    JsonObject o = list.add<JsonObject>();
    o["ID"] = id;
    o["Type"] = "Text";
    o["StartX"] = 40;
    o["StartY"] = y;
    o["Width"] = FRAME_CANVAS_W - 80;
    o["Height"] = font_size + 12;
    o["Align"] = 0; // 0=izq, 1=der, 2=centro
    o["FontSize"] = font_size;
    o["FontID"] = FRAME_FONT_ID;
    o["FontColor"] = color;
    o["BgColor"] = COLOR_BG;
    o["TextMessage"] = msg;
}

} // namespace

const char *layout_scene_asset(Scene scene) {
    switch (scene) {
        case Scene::OFF:   return SCENE_PATH_OFF;
        case Scene::WARM:  return SCENE_PATH_WARM;
        case Scene::COOL:  return SCENE_PATH_COOL;
        case Scene::RED:   return SCENE_PATH_RED;
        case Scene::FOCUS: return SCENE_PATH_FOCUS;
        default:           return SCENE_PATH_OFF;
    }
}

String layout_build(const RoomState &state) {
    JsonDocument doc;
    doc["Command"] = "Device/EnterCustomControlMode";

    // Los dos campos de abajo llevan un typo en el firmware de Divoom
    // ("Backgroud", sin la n). Escribirlos bien hace que el comando falle
    // EN SILENCIO. No corregir.
#if SCENE_ASSETS_READY
    doc["BackgroudImageLocalFlag"] = 1;
    doc["BackgroudImageAddr"] = layout_scene_asset(state.scene);
#else
    // Todavia no hay JPG empujados por adb al aparato. Arrancar sin fondo
    // evita quedarse en negro por una ruta inexistente.
    doc["BackgroudImageLocalFlag"] = 0;
    doc["BackgroudImageAddr"] = "";
#endif

    JsonArray list = doc["DispList"].to<JsonArray>();

    // Reloj grande arriba. Se actualiza solo, no hay que parchearlo.
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = 1;
        o["Type"] = "Time";
        o["StartX"] = 40;
        o["StartY"] = 60;
        o["Width"] = FRAME_CANVAS_W - 80;
        o["Height"] = 150;
        o["Align"] = 2;
        o["FontSize"] = 120;
        o["FontID"] = FRAME_FONT_ID;
        o["FontColor"] = COLOR_FG;
        o["BgColor"] = COLOR_BG;
    }

    // Los 6 slots de texto, que es el tope del firmware.
    add_text(list, SLOT_LIGHTS, 320, 48, COLOR_FG,   scene_label(state.scene));
    add_text(list, SLOT_PC,     400, 36, COLOR_DIM,  "PC: --");
    add_text(list, SLOT_POMO,   470, 36, COLOR_DIM,  "Pomodoro: --");
    add_text(list, SLOT_NET,    540, 28, COLOR_DIM,  "net: --");
    add_text(list, SLOT_HEALTH, 600, 28, COLOR_DIM,  "flota: --");
    add_text(list, SLOT_NOTE,   660, 28, COLOR_DIM,  "");

    // Relleno de 1x1 fuera de la vista. El firmware cachea las propiedades
    // de cada elemento por (Type, posicion-en-DispList), no por ID: si se
    // reinstala un layout del mismo largo, reutiliza la geometria vieja y
    // solo cambia TextMessage. Cambiar el largo de la lista fuerza el
    // reset. Alternativa: llamar ExitCustomControlMode antes de cada
    // instalacion (mas limpio pero hace parpadear la pantalla).
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = 99;
        o["Type"] = "Year";
        o["StartX"] = 0;
        o["StartY"] = FRAME_CANVAS_H + 10;
        o["Width"] = 1;
        o["Height"] = 1;
        o["Align"] = 0;
        o["FontSize"] = 8;
        o["FontID"] = FRAME_FONT_ID;
        o["FontColor"] = COLOR_BG;
        o["BgColor"] = COLOR_BG;
    }

    String out;
    serializeJson(doc, out);
    return out;
}

String layout_text_patch(const RoomState &state) {
    JsonDocument doc;
    doc["Command"] = "Device/UpdateDisplayItems";
    JsonArray list = doc["DispList"].to<JsonArray>();

    char buf[64];

    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_LIGHTS;
        if (state.lights_on) {
            snprintf(buf, sizeof(buf), "%s  %d%%", scene_label(state.scene),
                     (int)((state.brightness * 100) / 255));
        } else {
            snprintf(buf, sizeof(buf), "Luces apagadas");
        }
        o["TextMessage"] = buf;
    }

    // Placeholders: estos tres slots se llenaran cuando wake-up-system
    // publique su estado (ver "Ideas abiertas" en CLAUDE.md). Por ahora se
    // mandan igual para que el layout no muestre texto obsoleto.
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_PC;
        o["TextMessage"] = "PC: --";
    }
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_POMO;
        o["TextMessage"] = "Pomodoro: --";
    }
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_NET;
        snprintf(buf, sizeof(buf), "net %ld dBm  up %lus",
                 (long)state.wifi_rssi, (unsigned long)state.uptime_s);
        o["TextMessage"] = buf;
    }
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_HEALTH;
        if (state.wled_reachable) {
            snprintf(buf, sizeof(buf), "WLED ok  heap %luK",
                     (unsigned long)(state.free_heap / 1024));
        } else {
            snprintf(buf, sizeof(buf), "WLED CAIDO (%lu)",
                     (unsigned long)state.wled_failures);
        }
        o["TextMessage"] = buf;
    }

    String out;
    serializeJson(doc, out);
    return out;
}
