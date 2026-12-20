#pragma once

#include "core/state_types.h"

// Vigila a las OTRAS placas de la flota y mete sus eventos en la misma cola
// de logs del marco, con prefijo de origen.
//
// Hoy solo hay una vigilable: 192.168.0.133, que expone un JSON de estado en
// "/" con uptime, rssi, heap, pomodoro y last_wled_error. El ESP32 de WLED
// corre firmware WLED de fabrica (no expone nada propio) y el de
// ../wake-up-system todavia no tiene endpoint.
//
// Se loguea SOLO cuando algo cambia. Si se empujara el estado en cada
// sondeo, los tres renglones del marco se llenarian del mismo mensaje
// repetido y la cola dejaria de servir para ver que paso.

// Sondea a los peers si ya toca. Actualiza los campos de pomodoro de
// `state` cuando un peer los reporta.
void peers_poll(RoomState *state);
