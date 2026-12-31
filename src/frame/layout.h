#pragma once

#include <Arduino.h>

#include "core/state_types.h"

// Construye el DispList del modo custom como JSON serializado.
String layout_build(const RoomState &state);

// Construye el payload de Device/UpdateDisplayItems con los 6 textos.
String layout_text_patch(const RoomState &state);

// Nombre del PNG de pixel art para el color actual, o nullptr si no hay
// variante para ese color. Lo usa main.cpp para saber cuando hay que
// invalidar el cache del marco antes de reinstalar.
const char *art_variant(const RoomState &st);

// Indice de la variante (0..ART_VARIANT_COUNT-1), o -1 si no hay arte para ese estado. Lo usa
// main.cpp para detectar cuando hay que invalidar el cache del marco.
int art_index(const RoomState &st);

// Ruta de la imagen de fondo correspondiente a la escena.
const char *layout_scene_asset(Scene scene);

// IDs de los slots de texto. Son estables: el patch los referencia por ID,
// asi que no reordenar sin actualizar layout_text_patch().
enum TextSlot : int {
    SLOT_GREETING = 10,   // saludo aleatorio (ver frame/greetings.h)
    SLOT_LOG4     = 11,   // el mas viejo de los cinco
    SLOT_POMO     = 12,   // Pomodoro: VACIO salvo que haya uno activo
    SLOT_LOG0     = 13,   // cola de logs, el mas reciente
    SLOT_LOG1     = 14,
    SLOT_LOG2     = 15,
    SLOT_LOG3     = 17,
};

// VERIFICADO el 2026-12-20: el tope de 6 elementos Text que documenta la
// comunidad (github.com/dragonpaw/divoom) NO aplica a este firmware. Se
// instalaron 8 y el septimo se dibujo sin problema. Por eso el cuadro de
// color es un Text aparte y no hubo que sacrificar un slot.
//
// Lo que SI pasa: el texto se envuelve al Width y se RECORTA al Height. Un
// mensaje largo en un elemento de una linea de alto sale cortado, con la
// segunda linea asomando recortada por abajo.

// Historia de los slots:
//
// - El de la PC se quito: ../wake-up-system esta pausado hasta 2027 y la
//   linea mostraba "PC: --" permanentemente. Un dashboard con campos
//   muertos entrena a no mirarlo.
// - El de "net" (RSSI + uptime) se quito: era diagnostico puro y no decia
//   nada util en el dia a dia.
// - El de "flota" (WLED ok / heap) se quito porque la cola de logs lo
//   absorbe con mas contexto: cuando WLED se cae, el log lo dice y se queda
//   visible en vez de ser un campo que hay que interpretar.
// - El del Pomodoro sigue, pero ahora es dinamico: vacio mientras no haya
//   sesion activa.
