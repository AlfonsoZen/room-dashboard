#pragma once

#include "core/state_types.h"

// Servidor HTTP de estado. Un GET a / devuelve el RoomState completo como
// JSON. Existe para poder observar la placa sin el cable: leer el serial
// por usbip en WSL es fragil (ver STATUS_PORT en config.h).
//
// Mismo espiritu que el endpoint del ESP32 en 192.168.0.133, pero con el
// fuente versionado.

// `provider` lo llama el servidor para obtener una copia del estado. Lo
// inyecta main.cpp para que el servidor no tenga que conocer el mutex.
void status_server_begin(RoomState (*provider)());

// Atiende peticiones pendientes. Llamar seguido desde task_net.
void status_server_handle();
