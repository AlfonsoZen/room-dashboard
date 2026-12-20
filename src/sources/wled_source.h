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

// Clasifica un RGB en una de las escenas. Expuesta aparte porque es logica
// pura y es lo primero que vas a querer ajustar al ver el resultado real.
Scene scene_from_rgb(bool on, uint8_t r, uint8_t g, uint8_t b);

// Descarga /presets.json y cachea los nombres. Llamar una vez al arrancar:
// los presets casi nunca cambian y el payload es grande comparado con
// /json/state. Devuelve cuantos nombres se guardaron.
int wled_fetch_preset_names();

// Nombre del preset, o nullptr si no se conoce.
const char *wled_preset_name(int16_t id);
