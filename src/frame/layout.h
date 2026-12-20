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
    SLOT_LIGHTS = 10,   // estado de las luces / color
    SLOT_PC     = 11,   // PC encendida o no (via wake-up-system)
    SLOT_POMO   = 12,   // Pomodoro
    SLOT_NET    = 13,   // RSSI + uptime de esta placa
    SLOT_HEALTH = 14,   // salud de la flota de ESP32
    SLOT_NOTE   = 15,   // libre
};
