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

    // --- derivado ---
    Scene scene;

    // --- salud ---
    int32_t wifi_rssi;
    uint32_t uptime_s;
    uint32_t free_heap;
    uint32_t wled_failures;  // requests fallidos consecutivos
};

inline RoomState room_state_init() {
    RoomState s = {};
    s.scene = Scene::UNKNOWN;
    return s;
}

// true si el cambio amerita reinstalar el layout (caro) y no solo parchear
// texto (barato).
inline bool scene_changed(const RoomState &a, const RoomState &b) {
    return a.scene != b.scene;
}
