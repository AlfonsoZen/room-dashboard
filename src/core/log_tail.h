#pragma once

#include <esp_log.h>
#include <stdarg.h>
#include <stddef.h>

// Cola circular con los ultimos renglones de log de esta placa, para
// pintarlos en el marco estilo terminal.
//
// OJO con una trampa de Arduino-ESP32: esp32-hal-log.h REDEFINE ESP_LOGI
// como log_i -> log_printf, que es printf pelon y NO pasa por
// esp_log_set_vprintf (verificado en el header del framework instalado,
// linea 211). O sea que enganchar esp_log NO captura los logs propios.
//
// Por eso hay dos caminos:
//   - El hook de esp_log, que si atrapa lo que venga del stack de IDF/Wi-Fi.
//   - Las macros RD_LOGx de abajo, para los logs propios: empujan a la cola
//     y reenvian a ESP_LOGx para que el serial se vea igual que siempre.

// Cuantos renglones se conservan y se pintan.
#define LOG_TAIL_LINES 3

// Largo util por renglon. A FontSize 22 sobre 720 px caben ~46 caracteres;
// mas alla se corta en pantalla, asi que se trunca aqui.
#define LOG_TAIL_LEN 48

// Instala el hook. Llamar una vez en setup(), despues de Serial.begin().
void log_tail_begin();

// Empuja un renglon ya formateado. La usan las macros RD_LOGx.
void log_tail_pushf(char level, const char *tag, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

// Usar estas en vez de ESP_LOGx para lo que deba verse en el marco.
#define RD_LOGI(tag, fmt, ...)                               \
    do {                                                     \
        log_tail_pushf('I', tag, fmt, ##__VA_ARGS__);        \
        ESP_LOGI(tag, fmt, ##__VA_ARGS__);                   \
    } while (0)

#define RD_LOGW(tag, fmt, ...)                               \
    do {                                                     \
        log_tail_pushf('W', tag, fmt, ##__VA_ARGS__);        \
        ESP_LOGW(tag, fmt, ##__VA_ARGS__);                   \
    } while (0)

#define RD_LOGE(tag, fmt, ...)                               \
    do {                                                     \
        log_tail_pushf('E', tag, fmt, ##__VA_ARGS__);        \
        ESP_LOGE(tag, fmt, ##__VA_ARGS__);                   \
    } while (0)

// Renglon i, siendo 0 el mas reciente. Nunca devuelve nullptr: si no hay
// nada todavia, devuelve cadena vacia.
const char *log_tail_line(size_t i);
