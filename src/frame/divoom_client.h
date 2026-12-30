#pragma once

#include <Arduino.h>

#include "core/state_types.h"

// Capa de transporte hacia el Divoom Times Frame.
//
// Grado de confianza de cada comando (importa: Divoom no publico API
// oficial para el Times Frame; todo esto viene de ingenieria inversa de la
// comunidad):
//
//   ALTO   - Channel/GetClockInfo, Channel/SetBrightness, Channel/OnOffScreen
//            Device/EnterCustomControlMode, Device/UpdateDisplayItems
//            Device/ExitCustomControlMode
//            (documentados en github.com/dragonpaw/divoom, docs/api.md)
//
//   ALTO   - Channel/GetAmbientLight y Channel/SetAmbientLight
//            Los 26 LEDs RGB. DESCUBIERTOS el 2026-12-19 probando el
//            espacio de nombres a ciegas; Set verificado por lectura de
//            vuelta. Channel/SetRGBInfo (lo que documenta la comunidad para
//            el Times GATE) NO EXISTE en el Frame.

// Lee Channel/GetClockInfo. Sirve de ping: confirma IP correcta y que el
// puerto 9000 responde.
bool frame_ping(String *out_body = nullptr);

// Lee el ClockId actual via Channel/GetClockInfo. Devuelve -1 si el marco
// no responde o la respuesta no trae el campo. Se usa para detectar que una
// persona cambio el dial desde la app (ver MANUAL_OVERRIDE_MS en config.h).
int32_t frame_get_clock_id();

bool frame_set_brightness(uint8_t pct_0_100);
bool frame_screen(bool on);

// Instala el layout completo. Caro: reinstala geometria y fondo.
// OJO con el cache: el firmware indexa propiedades por (Type, posicion en
// DispList), NO por ID. Reinstalar un layout del mismo largo reutiliza la
// geometria vieja. layout_build() mete un elemento relleno al final para
// forzar el refresco; ver el comentario ahi.
bool frame_install_layout(const RoomState &state);

// Parchea solo los textos. Barato: ~200 bytes de JSON, es el canal normal
// de datos dinamicos.
bool frame_patch_text(const RoomState &state);

// Devuelve el marco a su dial normal. Llamar siempre al apagar/reiniciar,
// para no dejarlo clavado en modo custom.
bool frame_exit_custom();

// Tine los 26 LEDs RGB del marco (la "ambient light").
//
// Campos reales del aparato, tal como los reporta Channel/GetAmbientLight:
//   Color         "#rrggbb"
//   Brightness    0-100
//   EqOnOff       1 = los LEDs reaccionan al microfono; 0 = color fijo
//   ColorCycle    1 = ciclo automatico de color
//   SelectEffect  indice de efecto predefinido
//
// Se mandan los cinco siempre: omitir alguno deja el valor anterior, y eso
// hace que el resultado dependa de lo ultimo que haya tocado la app.
//
// eq_on = true: los LEDs reaccionan al microfono del marco (modo Musica).
bool frame_set_ambient_light(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness_0_100,
                             bool eq_on);

// Apaga los LEDs (brillo 0), para espejar las luces del cuarto apagadas.
bool frame_ambient_off();
