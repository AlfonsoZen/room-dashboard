#pragma once

#include <Arduino.h>

#include "core/state_types.h"

// Construye el DispList del modo custom como JSON serializado.
String layout_build(const RoomState &state);

// Construye el payload de Device/UpdateDisplayItems con los 6 textos.
String layout_text_patch(const RoomState &state);

// Ruta de la imagen de fondo correspondiente a la escena.
const char *layout_scene_asset(Scene scene);

// IDs de los slots de texto. Son estables: el patch los referencia por ID,
// asi que no reordenar sin actualizar layout_text_patch().
enum TextSlot : int {
    SLOT_GREETING = 10,   // saludo aleatorio (ver frame/greetings.h)
    SLOT_LIGHTS   = 11,   // "Luces: apagadas" / "Aurora" / "Calido 78%"
    SLOT_POMO     = 12,   // Pomodoro
    SLOT_NET      = 13,   // RSSI + uptime de esta placa
    SLOT_HEALTH   = 14,   // salud de la flota
    SLOT_NOTE     = 15,   // libre
};

// El slot de la PC se quito: el proyecto de ../wake-up-system esta pausado
// hasta 2027 y la linea mostraba "PC: --" permanentemente. Un dashboard con
// campos muertos entrena a no mirarlo.
