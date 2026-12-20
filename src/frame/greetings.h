#pragma once

#include <Arduino.h>

// Saludo aleatorio para el slot principal del marco, al estilo de los que da
// la app de escritorio de Claude: variados, calidos, con un guino nerd.
//
// Se cambia al arrancar y cada GREETING_ROTATE_MS. La aleatoriedad viene de
// esp_random(), que en el ESP32 es un RNG por hardware (ruido del radio), no
// de random() con semilla fija -- esa daria la MISMA secuencia en cada
// arranque, que es justo lo contrario de lo que se busca.
const char *greeting_pick();

// Devuelve el saludo actual sin elegir uno nuevo.
const char *greeting_current();

// Elige el primero. Llamar una vez en el arranque.
void greeting_init();
