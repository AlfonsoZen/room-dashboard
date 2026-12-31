#include "frame/layout.h"

#include <ArduinoJson.h>
#include <string.h>
#include <time.h>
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

// Los IDs de log no son consecutivos (SLOT_LOG3 = 17, porque 16 ya lo usa
// el cuadro de color), asi que no sirve SLOT_LOG0 + i.
int log_slot(int age) {
    static const int kSlots[LOG_TAIL_LINES] = { SLOT_LOG0, SLOT_LOG1, SLOT_LOG2 };
    return kSlots[age];
}

// Agrega un elemento de texto con la geometria comun.
void add_text(JsonArray list, int id, int y, int font_size, const char *color, const char *msg,
              int font_id = FRAME_FONT_ID, int width = FRAME_CANVAS_W - 80) {
    JsonObject o = list.add<JsonObject>();
    o["ID"] = id;
    o["Type"] = "Text";
    o["StartX"] = 40;
    o["StartY"] = y;
    o["Width"] = width;
    o["Height"] = font_size + 12;
    o["Align"] = 0; // 0=izq, 1=der, 2=centro
    o["FontSize"] = font_size;
    o["FontID"] = font_id;
    o["FontColor"] = color;
    o["BgColor"] = COLOR_BG;
    o["TextMessage"] = msg;
}

} // namespace

// Variante del pixel art para el color actual. nullptr = no hay arte para
// ese color y no se dibuja nada (mejor un hueco que una imagen que miente
// sobre el color del cuarto).
// Indice estable de la variante. Define la POSICION del elemento Image
// dentro del DispList, y eso es la clave de todo:
//
// El marco cachea las propiedades por (Type, posicion-en-DispList), y para
// los Image ese cache incluye el Url Y el bitmap ya descargado. Cambiar el
// Url no sirve de nada: el aparato ignora el nuevo y sigue pintando la
// primera imagen que bajo. Tampoco sirvio alternar el largo de la lista
// (que si refresca FontColor y geometria) ni meter un contador en la query
// de la URL.
//
// La solucion es no pelearse con el cache sino alinearse con el: si cada
// variante vive SIEMPRE en la misma posicion, el cache de esa posicion es
// correcto por construccion. La posicion 0 siempre sera roja, la 1 siempre
// azul, y nunca hay nada que invalidar.
//
// El unico Exit que queda es el del arranque. Llamarlo en cada cambio de
// color restauraba el dial anterior ~1.5s y se veia como si el marco
// "regresara al modo celular".
int art_index(const RoomState &st) {
    if (!st.lights_on) {
        // Luces apagadas: se elige entre el cuarto de dia y el de noche.
        // Si el reloj todavia no sincronizo, se asume noche: es cuando mas
        // se usa el aparato, y un cuarto oscuro de dia desentona menos que
        // uno iluminado de madrugada.
        struct tm t;
        if (!getLocalTime(&t, 50)) {
            return 5;
        }
        const bool de_dia = (t.tm_hour >= DAY_START_HOUR && t.tm_hour < DAY_END_HOUR);
        return de_dia ? 4 : 5;
    }
    const char *c = color_name(st.lights_on, st.r, st.g, st.b);
    if (strcmp(c, "rojo") == 0)    return 0;
    if (strcmp(c, "azul") == 0)    return 1;
    if (strcmp(c, "cian") == 0)    return 2;
    if (strcmp(c, "morado") == 0)  return 3;
    // Vecinos del morado: mas vale una variante cercana que un hueco.
    if (strcmp(c, "magenta") == 0) return 3;
    if (strcmp(c, "rosa") == 0)    return 3;
    // El 6 va DESPUES de dia/noche y no junto a los colores a proposito: el
    // cache del marco es por posicion, asi que las variantes nuevas se
    // agregan al final y nunca se renumeran las que ya existen.
    if (strcmp(c, "naranja") == 0) return 6;
    if (strcmp(c, "ambar") == 0)   return 6;
    return -1;
}

const char *art_file(int idx) {
    switch (idx) {
        case 0: return "cuarto-rojo.png";
        case 1: return "cuarto-azul.png";
        case 2: return "cuarto-cian.png";
        case 3: return "cuarto-morado.png";
        case 4: return "cuarto-dia.png";
        case 5: return "cuarto-noche.png";
        case 6: return "cuarto-naranja.png";
        default: return nullptr;
    }
}

const char *art_variant(const RoomState &st) {
    if (!st.lights_on) {
        return nullptr;
    }
    const char *c = color_name(st.lights_on, st.r, st.g, st.b);
    // Solo existen estas cuatro por ahora. Agregar aqui al subir mas a
    // assets/ del repo.
    if (strcmp(c, "cian") == 0)   return "cuarto-cian.png";
    if (strcmp(c, "azul") == 0)   return "cuarto-azul.jpg";
    if (strcmp(c, "rojo") == 0)   return "cuarto-rojo.jpg";
    if (strcmp(c, "morado") == 0) return "cuarto-morado.jpg";
    return nullptr;
}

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

    // AQUI IBA EL RELOJ (elemento Time, y 60..210). Se quito el 2026-12-20:
    // hay un Echo Spot junto al marco y la hora ya la da el, mejor y con
    // voz. Esa banda se le dio al pixel art (ART_SIZE 680 -> 780).
    //
    // OJO: quitar el reloj NO libera un slot de Text. El elemento Time no
    // contaba contra el tope de 6 (verificado el 2026-12-20, ver config.h).
    // Lo que libera son pixeles, no presupuesto.
    //
    // Y la placa SIGUE necesitando NTP: la hora elige entre el arte de dia
    // y el de noche en art_index(). No borrar configTzTime() de main.cpp
    // "porque ya no hay reloj" -- el sintoma seria arte nocturno a mediodia.

    // Los 6 slots de Text, que es el tope verificado del firmware.
    char pomo[32];
    pomodoro_line(state, pomo, sizeof(pomo));

    // El saludo se queda y sube a la banda que dejo el reloj: pasa de ir
    // debajo de la hora a ser la primera linea del marco.
    // Va a 760 de ancho y no a los 720 comunes: "Who's gonna carry the logs"
    // mide 742 en Orbitron a 48 y a 720 se partia en dos renglones, con el
    // segundo recortado por el Height.
    add_text(list, SLOT_GREETING, 70, 48, COLOR_FG, greeting_current(), UI_FONT_ID,
             FRAME_CANVAS_W - 40);
    // Con 3 renglones de log sobran slots de los 6, asi que el Pomodoro ya
    // no sacrifica ninguno: entra entre el saludo y el pixel art cuando hay
    // sesion, y simplemente no se agrega cuando no la hay.
    const int log_lines = LOG_TAIL_LINES;
    if (state.pomodoro_active) {
        add_text(list, SLOT_POMO, 150, 34, COLOR_OK, pomo, UI_FONT_ID);
    }

    // Pixel art del cuarto: ocupa casi todo el lienzo entre el saludo y la
    // cola de logs. Los Image tienen su propio tope (10) y no compiten con
    // los 6 de Text.
    // TODAS las variantes se declaran SIEMPRE, en orden fijo. La activa va
    // en su sitio y las demas se mandan fuera de pantalla.
    //
    // El porque: el cache de bitmaps del marco indexa por (Type, indice
    // entre elementos del mismo tipo) y nunca vuelve a pedir una URL que ya
    // bajo. Con un solo elemento Image siempre era el "Image #0" y el
    // aparato devolvia arte de otro color conforme el slot se ensuciaba.
    //
    // Declarandolas todas, el Image #2 SIEMPRE es cian y el #3 SIEMPRE es
    // morado: cada slot guarda su propia imagen desde el principio y no hay
    // nada que invalidar. Lo unico que cambia entre layouts es StartY, que
    // si se refresca (igual que FontColor) al alternar el largo de la lista.
    //
    // Cuesta que todas se descarguen la primera vez (~3 MB en total),
    // pero despues el cambio de color es instantaneo y SIN parpadeo. La
    // alternativa era ExitCustomControlMode, que limpia el cache pero
    // muestra el dial de fabrica ~1s en cada cambio: inaceptable.
    //
    // El tope de elementos Image es 10: con siete variantes quedan tres libres.
    const int idx = art_index(state);
    for (int k = 0; k < ART_VARIANT_COUNT; k++) {
        const bool activa = (k == idx);
        char url[200];
        snprintf(url, sizeof(url), "%s/%s", ART_BASE, art_file(k));

        JsonObject o = list.add<JsonObject>();
        o["ID"] = 30 + k;
        o["Type"] = "Image";
        o["StartX"] = activa ? ART_X : 0;
        o["StartY"] = activa ? ART_Y : (FRAME_CANVAS_H + 400);
        o["Width"] = ART_SIZE;
        o["Height"] = ART_SIZE;
        o["Align"] = 0;
        o["Url"] = url;
        o["ImgLocalFlag"] = 0;
        // Los Image exigen los campos de fuente aunque no signifiquen nada.
        o["FontSize"] = 12;
        o["FontID"] = FRAME_FONT_ID;
        o["FontColor"] = "#000000";
        o["BgColor"] = COLOR_BG;
    }

    // Cola de logs, abajo del todo. Se pinta del mas VIEJO arriba al mas
    // reciente abajo, como una terminal de verdad, con el color apagandose
    // hacia arriba (ver COLOR_LOG_* en config.h).
    const char *log_colors[LOG_TAIL_LINES] = { COLOR_LOG_OLD, COLOR_LOG_MID, COLOR_LOG_NEW };
    for (int i = LOG_TAIL_LINES - log_lines; i < LOG_TAIL_LINES; i++) {
        // log_tail_line(0) es el mas reciente, y va hasta ABAJO.
        const int age = LOG_TAIL_LINES - 1 - i;
        add_text(list, log_slot(age), LOG_FIRST_Y + i * LOG_LINE_SPACING,
                 LOG_FONT_SIZE, log_colors[i], log_tail_line(age), LOG_FONT_ID);
    }

    // Relleno de 1x1 fuera de la vista, que se AGREGA O NO en llamadas
    // alternas. Es el truco para invalidar el cache del marco, que indexa
    // las propiedades de cada elemento por (Type, posicion-en-DispList) y NO
    // por ID: reinstalar un layout del MISMO LARGO hace que el aparato
    // reutilice la geometria vieja y los FontColor nuevos se ignoren en
    // silencio.
    //
    // Eso fue justo el bug del 2026-12-20: la linea de Luces y el cuadro de
    // color se quedaban en el gris de "apagadas" aunque las luces estuvieran
    // en morado. La alternativa es llamar ExitCustomControlMode antes de
    // cada layout, pero eso mete un parpadeo de ~1.5s en CADA cambio de
    // color. Alternar el largo sale gratis.
    static bool filler = false;
    filler = !filler;
    if (filler) {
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
        o["ID"] = SLOT_POMO;
        pomodoro_line(state, buf, sizeof(buf));
        o["TextMessage"] = buf;
    }

    // Los renglones de log se mandan en cada ciclo: es lo que los
    // mantiene vivos en pantalla.
    for (int i = 0; i < LOG_TAIL_LINES; i++) {
        JsonObject o = list.add<JsonObject>();
        o["ID"] = log_slot(i);
        o["TextMessage"] = log_tail_line(i);
    }

    String out;
    serializeJson(doc, out);
    return out;
}
