#include "sources/peers.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include "core/config.h"
#include "core/log_tail.h"
#include "net/http_json.h"

namespace {

const char *TAG = "peers";

struct Peer {
    const char *label;   // prefijo que se ve en el marco, corto a proposito
    const char *host;
    const char *path;
};

const Peer kPeers[] = {
    { "pc", PEER_PC_HOST, "/" },
};

constexpr size_t kPeerCount = sizeof(kPeers) / sizeof(kPeers[0]);

// Ultimo estado visto, para loguear solo las transiciones.
struct PeerMemory {
    bool known;
    bool reachable;
    bool pomodoro_active;
    uint32_t uptime_s;
    char wled_error[40];
};

PeerMemory g_mem[kPeerCount] = {};
uint32_t g_last_poll_ms = 0;

void poll_one(size_t i, RoomState *state) {
    const Peer &p = kPeers[i];
    PeerMemory &mem = g_mem[i];

    String body;
    const bool ok = http_json(p.host, 80, p.path, "GET", String(), &body);

    if (!ok) {
        if (!mem.known || mem.reachable) {
            RD_LOGW(TAG, "[%s] no responde", p.label);
        }
        mem.known = true;
        mem.reachable = false;
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        if (!mem.known || mem.reachable) {
            RD_LOGW(TAG, "[%s] responde algo que no es JSON", p.label);
        }
        mem.known = true;
        mem.reachable = false;
        return;
    }

    const uint32_t uptime = doc["uptime_s"] | 0U;

    if (!mem.known || !mem.reachable) {
        RD_LOGI(TAG, "[%s] en linea, up %lus", p.label, (unsigned long)uptime);
    } else if (uptime < mem.uptime_s) {
        // El uptime solo baja si la placa se reinicio. Vale la pena verlo:
        // un reinicio silencioso a media madrugada es justo lo que este
        // dashboard existe para delatar.
        RD_LOGW(TAG, "[%s] se reinicio (up %lus)", p.label, (unsigned long)uptime);
    }

    // Pomodoro: si el peer lo reporta, alimenta la linea del marco.
    const bool pomo = doc["pomodoro_active"] | false;
    if (doc["pomodoro_active"].is<bool>()) {
        state->pomodoro_active = pomo;
        state->pomodoro_remaining_s = doc["pomodoro_remaining_s"] | 0U;

        if (mem.known && pomo != mem.pomodoro_active) {
            RD_LOGI(TAG, "[%s] pomodoro %s", p.label, pomo ? "iniciado" : "terminado");
        }
    }
    mem.pomodoro_active = pomo;

    // Errores que el peer reporta de su propio lado.
    const char *err = doc["last_wled_error"] | "";
    if (strncmp(err, mem.wled_error, sizeof(mem.wled_error) - 1) != 0) {
        strncpy(mem.wled_error, err, sizeof(mem.wled_error) - 1);
        mem.wled_error[sizeof(mem.wled_error) - 1] = '\0';
        if (err[0] != '\0') {
            RD_LOGW(TAG, "[%s] %s", p.label, err);
        } else if (mem.known) {
            RD_LOGI(TAG, "[%s] error de WLED resuelto", p.label);
        }
    }

    mem.known = true;
    mem.reachable = true;
    mem.uptime_s = uptime;
}

} // namespace

void peers_poll(RoomState *state) {
    const uint32_t now = millis();
    if (g_last_poll_ms != 0 && (now - g_last_poll_ms) < PEER_POLL_INTERVAL_MS) {
        return;
    }
    g_last_poll_ms = now;

    for (size_t i = 0; i < kPeerCount; i++) {
        poll_one(i, state);
    }
}
