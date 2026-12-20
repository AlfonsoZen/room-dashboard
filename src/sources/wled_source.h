#pragma once

#include "core/state_types.h"

// Consulta http://WLED_HOST/json/state y actualiza los campos de WLED en
// `state` (lights_on, brightness, color, scene). Los campos de salud los
// llena el llamador.
//
// En caso de fallo deja el ultimo color conocido intacto y solo marca
// wled_reachable = false e incrementa wled_failures: una luz que se ve
// "congelada" miente menos que una que salta a negro porque se perdio un
// paquete.
bool wled_poll(RoomState *state);

// Clasifica un RGB en una de las escenas. La escena NO es para mostrarse:
// existe para elegir la imagen de fondo pre-horneada, que es un conjunto
// chico y discreto. Para texto usar color_name().
Scene scene_from_rgb(bool on, uint8_t r, uint8_t g, uint8_t b);

// Nombre legible del color, via HSV.
//
// Reemplaza al uso que se le daba a scene_from_rgb() para la etiqueta de
// pantalla. Esa comparaba canales a lo bruto ("es azul si b >= r"), asi que
// azul, morado y magenta salian TODOS como "Frio" -- bug reportado por el
// usuario el 2026-12-19 probando desde la UI de WLED.
const char *color_name(bool on, uint8_t r, uint8_t g, uint8_t b);

// Escala un RGB por el brillo de WLED (0-255) y lo escribe como "#rrggbb".
// Sirve para que el cuadro de color del marco refleje tambien la
// intensidad, no solo el matiz. `out` necesita 8 bytes.
void color_hex_scaled(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness, char *out);

// Descarga /presets.json y cachea los nombres. Llamar una vez al arrancar:
// los presets casi nunca cambian y el payload es grande comparado con
// /json/state. Devuelve cuantos nombres se guardaron.
int wled_fetch_preset_names();

// Nombre del preset, o nullptr si no se conoce.
const char *wled_preset_name(int16_t id);
