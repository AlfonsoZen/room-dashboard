#include "frame/layout.h"

#include <ArduinoJson.h>
#include <stdio.h>

#include "core/log_tail.h"
#include "frame/greetings.h"
#include "sources/wled_source.h"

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

// Arma la linea de Luces. Prioridad: preset > color > apagado.
// El nombre del preset gana porque es mas informativo que el color: cuando
// corre "Aurora", decir "Morado 80%" describe un instante de un efecto que
// esta cambiando, no lo que de verdad esta pasando.
void lights_line(const RoomState &st, char *buf, size_t n) {
    if (!st.lights_on) {
        snprintf(buf, n, "Luces: apagadas");
        return;
    }

    const char *preset = wled_preset_name(st.preset_id);
    const unsigned pct = (st.brightness * 100U) / 255U;

    if (preset != nullptr) {
        snprintf(buf, n, "Luces: %s  %u%%", preset, pct);
    } else {
        snprintf(buf, n, "Luces: %s  %u%%", scene_label(st.scene), pct);
    }
}

// Linea del Pomodoro. Cadena vacia = el slot no se ve. Es la forma de
// "ocultar" un elemento: el firmware del marco no permite quitarlos de un
// layout ya instalado, solo parchear su texto.
void pomodoro_line(const RoomState &st, char *buf, size_t n) {
    if (!st.pomodoro_active) {
        buf[0] = '\0';
        return;
    }
    const unsigned m = st.pomodoro_remaining_s / 60U;
    const unsigned sec = st.pomodoro_remaining_s % 60U;
    snprintf(buf, n, "Pomodoro  %02u:%02u", m, sec);
}

// Agrega un elemento de texto con la geometria comun.
void add_text(JsonArray list, int id, int y, int font_size, const char *color, const char *msg,
              int font_id = FRAME_FONT_ID) {
    JsonObject o = list.add<JsonObject>();
    o["ID"] = id;
    o["Type"] = "Text";
    o["StartX"] = 40;
    o["StartY"] = y;
    o["Width"] = FRAME_CANVAS_W - 80;
    o["Height"] = font_size + 12;
    o["Align"] = 0; // 0=izq, 1=der, 2=centro
    o["FontSize"] = font_size;
    o["FontID"] = font_id;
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
    char lights[64];
    lights_line(state, lights, sizeof(lights));

    char pomo[32];
    pomodoro_line(state, pomo, sizeof(pomo));

    add_text(list, SLOT_GREETING, 320, 48, COLOR_FG,   greeting_current());
    add_text(list, SLOT_LIGHTS,   400, 36, COLOR_FG,   lights);
    add_text(list, SLOT_POMO,     470, 36, COLOR_OK,   pomo);

    // Cola de logs, abajo del todo. Se pinta del mas VIEJO arriba al mas
    // reciente abajo, como una terminal de verdad, con el color apagandose
    // hacia arriba (ver COLOR_LOG_* en config.h).
    const char *log_colors[LOG_TAIL_LINES] = { COLOR_LOG_OLD, COLOR_LOG_MID, COLOR_LOG_NEW };
    for (int i = 0; i < LOG_TAIL_LINES; i++) {
        // log_tail_line(0) es el mas reciente, y va hasta ABAJO.
        const int age = LOG_TAIL_LINES - 1 - i;
        add_text(list, SLOT_LOG0 + age, LOG_FIRST_Y + i * LOG_LINE_SPACING,
                 LOG_FONT_SIZE, log_colors[i], log_tail_line(age), LOG_FONT_ID);
    }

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
        o["ID"] = SLOT_GREETING;
        o["TextMessage"] = greeting_current();
    }
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_LIGHTS;
        lights_line(state, buf, sizeof(buf));
        o["TextMessage"] = buf;
    }
    {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_POMO;
        pomodoro_line(state, buf, sizeof(buf));
        o["TextMessage"] = buf;
    }

    // Los tres renglones de log se mandan en cada ciclo: es lo que los
    // mantiene vivos en pantalla.
    for (int i = 0; i < LOG_TAIL_LINES; i++) {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = SLOT_LOG0 + i;
        o["TextMessage"] = log_tail_line(i);
    }

    String out;
    serializeJson(doc, out);
    return out;
}
