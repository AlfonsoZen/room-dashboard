#include "core/log_tail.h"

#include <esp_log.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

char g_lines[LOG_TAIL_LINES][LOG_TAIL_LEN];
size_t g_newest = 0;  // indice del renglon mas reciente
bool g_any = false;

vprintf_like_t g_prev = nullptr;

// Spinlock y no mutex: el hook puede correr desde cualquier tarea, y un
// mutex haria deadlock si algun dia se loguea desde una ISR.
portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;

// Compacta el formato de Arduino, que se ve asi:
//   [   397][I][main.cpp:47] task_wifi(): [main] Wi-Fi ok, IP: 192.168.0.44
// y en el marco solo cabe lo ultimo. Deja: "I> Wi-Fi ok, IP: 192.168.0.44".
void compact(const char *src, char *dst, size_t n) {
    char level = '?';
    const char *p = src;

    // Nivel: primer caracter dentro del segundo par de corchetes.
    const char *lb = strchr(p, '[');
    if (lb != nullptr) {
        lb = strchr(lb + 1, '[');
        if (lb != nullptr && lb[1] != '\0') {
            level = lb[1];
        }
    }

    // El mensaje real empieza despues de "(): ". Si no esta (logs que no
    // vienen de los macros de Arduino), se usa la linea tal cual.
    const char *msg = strstr(p, "(): ");
    msg = (msg != nullptr) ? msg + 4 : p;

    // El tag "[main] " es redundante con el nivel y se come 7 caracteres de
    // los 48 que hay.
    if (msg[0] == '[') {
        const char *close = strchr(msg, ']');
        if (close != nullptr && close[1] == ' ') {
            msg = close + 2;
        }
    }

    snprintf(dst, n, "%c> %s", level, msg);

    // Fuera saltos de linea y retornos: en el marco se verian como basura.
    for (char *c = dst; *c != '\0'; c++) {
        if (*c == '\n' || *c == '\r') {
            *c = '\0';
            break;
        }
    }
}

void push_line(const char *line) {
    if (line[0] == '\0') {
        return;
    }
    taskENTER_CRITICAL(&g_lock);
    g_newest = (g_newest + 1) % LOG_TAIL_LINES;
    strncpy(g_lines[g_newest], line, LOG_TAIL_LEN - 1);
    g_lines[g_newest][LOG_TAIL_LEN - 1] = '\0';
    g_any = true;
    taskEXIT_CRITICAL(&g_lock);
}

int hook(const char *fmt, va_list args) {
    // va_copy obligatorio: args se consume al formatear, y despues hay que
    // reenviarlo intacto al handler anterior.
    va_list copy;
    va_copy(copy, args);
    char raw[192];
    vsnprintf(raw, sizeof(raw), fmt, copy);
    va_end(copy);

    char line[LOG_TAIL_LEN];
    compact(raw, line, sizeof(line));

    // Las lineas vacias (saltos sueltos) no ocupan un renglon del marco.
    if (strcmp(line, "?> ") != 0) {
        push_line(line);
    }

    return (g_prev != nullptr) ? g_prev(fmt, args) : vprintf(fmt, args);
}

} // namespace

void log_tail_begin() {
    memset(g_lines, 0, sizeof(g_lines));
    g_prev = esp_log_set_vprintf(hook);
}

const char *log_tail_line(size_t i) {
    if (i >= LOG_TAIL_LINES || !g_any) {
        return "";
    }
    // 0 = el mas reciente, contando hacia atras en el buffer circular.
    const size_t idx = (g_newest + LOG_TAIL_LINES - i) % LOG_TAIL_LINES;
    return g_lines[idx];
}

void log_tail_pushf(char level, const char *tag, const char *fmt, ...) {
    char msg[LOG_TAIL_LEN + 64];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    // El tag no se pinta: con 48 caracteres utiles, "[frame] " se come la
    // sexta parte del renglon y el nivel ya dice bastante.
    (void)tag;

    char line[LOG_TAIL_LEN];
    snprintf(line, sizeof(line), "%c> %s", level, msg);
    push_line(line);
}
