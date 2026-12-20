#include "frame/greetings.h"

#include <esp_random.h>
#include <string.h>

namespace {

// Ojo con el ancho: el slot va a FontSize 48 sobre 720 px utiles, asi que
// pasarse de ~26 caracteres se corta. Los de abajo estan dentro.
//
// Sin acentos ni enes a proposito mientras no se confirme que la fuente del
// marco (FontID 52) los renderiza.
const char *const kGreetings[] = {
    "Hola Alfonso",
    "Que onda, Alfonso",
    "Hola, mundo",
    "Alfonso.exe cargado",
    "HTTP 200 OK, Alfonso",
    "sudo saludar alfonso",
    "while(1) { hola(); }",
    "git commit -m 'hola'",
    "240 pixeles a tus ordenes",
    "26 LEDs te saludan",
    "ping alfonso: 0% perdida",
    "Compilando saludos 100%",
    "Tu cuarto, en 800x1280",
    "No es un bug, es un saludo",
    "Hola desde el Allwinner",
    "Cafe: not found",
    "Buenas, humano",
    "Hola, soy tu marco",
    "Segmentation fault :)",
    "ESP32 reportandose",
    "Todo verde por aca",
    "0x48 0x6F 0x6C 0x61",
    "Uptime: suficiente",
    "Que onda, compilador",
    "Listo para romper algo",
    "Hola, jefe",
    "Esperando instrucciones",
    "rm -rf aburrimiento",
};

constexpr size_t kCount = sizeof(kGreetings) / sizeof(kGreetings[0]);

size_t g_index = 0;

// Saludo escrito a mano. Mientras no este vacio, gana sobre el aleatorio.
char g_custom[48] = {0};

} // namespace

void greeting_set_custom(const char *text) {
    if (text == nullptr || text[0] == '\0') {
        g_custom[0] = '\0';
        return;
    }
    strncpy(g_custom, text, sizeof(g_custom) - 1);
    g_custom[sizeof(g_custom) - 1] = '\0';
}

bool greeting_is_custom() {
    return g_custom[0] != '\0';
}

void greeting_init() {
    g_index = esp_random() % kCount;
}

const char *greeting_pick() {
    // Evita repetir el mismo dos veces seguidas: ver el mismo saludo dos
    // rotaciones al hilo se lee como que el aparato se trabo.
    size_t next = g_index;
    if (kCount > 1) {
        while (next == g_index) {
            next = esp_random() % kCount;
        }
    }
    g_index = next;
    return kGreetings[g_index];
}

const char *greeting_current() {
    return greeting_is_custom() ? g_custom : kGreetings[g_index];
}
