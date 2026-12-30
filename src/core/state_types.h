#pragma once

#include <stdint.h>

// Escena visual del cuarto. Se mapea 1:1 a una imagen pre-horneada en el
// almacenamiento del marco (ver SCENE_PATH_* en config.h).
enum class Scene : uint8_t {
    UNKNOWN = 0,
    OFF,     // luces apagadas
    WARM,    // ambar / calido
    COOL,    // azul / frio
    RED,     // rojo dominante
    FOCUS,   // sesion de Pomodoro en curso
};

// Snapshot de lo que sabemos del cuarto. Lo produce la capa de sources/ y
// lo consume la capa de frame/. Es POD a proposito: se copia bajo mutex sin
// asignar memoria.
struct RoomState {
    // --- WLED ---
    bool wled_reachable;
    bool lights_on;
    uint8_t brightness;      // 0-255, como lo reporta WLED
    uint8_t r, g, b;         // color primario del segmento 0

    // Preset de WLED activo. -1 = ninguno (WLED lo reporta como ps: -1).
    // Cuando hay uno, el marco muestra su NOMBRE en vez del color: es mas
    // informativo decir "Aurora" que "Morado 80%".
    int16_t preset_id;

    // Modo Musica activo en el segmento principal (ver WLED_MUSIC_FX). Los
    // LEDs del marco pasan a reaccionar a su propio microfono.
    bool music_mode;

    // --- derivado ---
    Scene scene;

    // --- pomodoro ---
    // Hoy nadie los llena: el Pomodoro vive en el puente Node.js de
    // ../cob-rgbw-led-strip, que no corre. La linea del marco se queda
    // VACIA mientras pomodoro_active sea false, en vez de mostrar
    // "Pomodoro: --" permanentemente.
    bool pomodoro_active;
    uint32_t pomodoro_remaining_s;

    // --- marco ---
    // Viven aqui para que el servidor de estado pueda publicarlos sin
    // hablarle al marco por su cuenta.
    bool frame_reachable;
    bool override_active;      // una persona tomo el control desde la app
    uint32_t override_left_s;  // segundos que faltan para retomar
    int32_t frame_clock_id;    // -1 = desconocido

    // --- salud ---
    int32_t wifi_rssi;
    uint32_t uptime_s;
    uint32_t free_heap;
    uint32_t wled_failures;  // requests fallidos consecutivos
};

inline RoomState room_state_init() {
    RoomState s = {};
    s.scene = Scene::UNKNOWN;
    s.frame_clock_id = -1;
    s.preset_id = -1;
    return s;
}

// true si el cambio amerita reinstalar el layout (caro) y no solo parchear
// texto (barato).
inline bool scene_changed(const RoomState &a, const RoomState &b) {
    return a.scene != b.scene;
}
