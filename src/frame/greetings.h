#pragma once

#include <Arduino.h>

// Saludo aleatorio para el slot principal del marco, al estilo de los que da
// la app de escritorio de Claude: variados, calidos, con un guino nerd.
//
// La bolsa es una sola y mezcla tres cosas: los saludos de siempre, los
// preceptos estoicos (varios con su glosa, porque "amor fati" a secas no
// dice nada) y citas de Goggins, Deida, Maltz, Newport y Holiday, estas en
// su idioma original. Van revueltos a proposito: la gracia es no saber que
// toca.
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

// Fija un saludo escrito a mano y PAUSA la rotacion automatica, para que
// no se lo lleve el siguiente ciclo de 10 minutos. Pasar nullptr o cadena
// vacia reanuda la rotacion.
void greeting_set_custom(const char *text);

// true si hay un saludo fijo puesto. La rotacion automatica lo respeta.
bool greeting_is_custom();
