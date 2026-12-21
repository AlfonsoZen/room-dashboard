#include "frame/greetings.h"

#include <esp_random.h>
#include <string.h>

namespace {

// Ojo con el ancho: el slot va a FontSize 48 sobre 760 px utiles. El marco
// SI hace wrap, pero el elemento solo tiene alto para un renglon, asi que lo
// que baja al segundo sale recortado.
//
// El limite es en PIXELES, no en caracteres: Orbitron-Black (UI_FONT_ID 414)
// es proporcional, y dos frases de 26 caracteres miden 719 y 742. Medido el
// 2026-12-21 con el TTF del propio marco (Device/GetLocalFontList da la ruta
// en f.divoom-gz.com): la mas ancha es "Who's gonna carry the logs", 742 px.
// Medir asi cualquier frase nueva de mas de ~24 caracteres.
//
// Por eso las citas van sin atribucion: el nombre del autor no cabe. Y por
// eso varias estan recortadas respecto al original ("Who's gonna carry the
// logs" por la frase completa, que son 41 caracteres).
//
// REGLA DE IDIOMA, fijada el 2026-12-21: la bolsa se parte por autor, no
// por frase. Si el bestseller del autor se escribio en ingles, TODO su
// bloque va en ingles -- sus titulos, sus frases marcadas y tambien las
// glosas nuestras. Aplica a Goggins, Deida, Maltz, Newport y Holiday:
// "Deep Work" no es "Trabajo profundo".
//
// Lo demas se queda en espanol: los preceptos estoicos y Marco, Seneca y
// Epicteto, cuyo original es griego o latin, no ingles. Ahi el espanol es
// una traduccion tan legitima como cualquier otra.
//
// No mezclar idiomas DENTRO de un bloque: era el estado anterior y se leia
// como descuido.
//
// Bajar FontSize solo para las largas tampoco es opcion, porque
// FontSize es geometria y cambiarla obliga a reinstalar el layout, o sea un
// parpadeo cada 10 minutos (ver CLAUDE.md seccion 2).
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

    // --- Preceptos estoicos, con su definicion cuando cabe -------------
    // El latin solo se explica a si mismo la mitad de las veces, asi que
    // varios van en pareja: el precepto suelto y el precepto glosado.
    "Memento mori",
    "Memento mori: moriras",
    "Memento vivere",
    "Amor fati",
    "Amor fati: amalo todo",
    "Carpe diem",
    "Carpe diem: toma el dia",
    "Festina lente",
    "Apresurate despacio",
    "Premeditatio malorum",
    "Imagina el mal primero",
    "Dicotomia del control",
    "Lo que no depende de ti",
    "Ataraxia: calma sin ruido",
    "Apatheia: sin pasiones",
    "Sympatheia: todo conecta",
    "Prosoche: atencion plena",
    "Logos: el orden del todo",
    "Virtud: lo unico bueno",
    "Vive segun la naturaleza",
    "Summum bonum: la virtud",

    // --- Los tres de siempre: Marco, Seneca, Epicteto -------------------
    "El obstaculo es el camino",
    "Sufres mas en la cabeza",
    "No falta tiempo, se tira",
    "Quien teme, ya sufrio",
    "Te hiere tu juicio",
    "Ninguna cosa te ofende",
    "Haz lo tuyo, callado",
    "Se bueno, no lo discutas",
    "La suerte es preparacion",
    "No pidas, acepta",

    // --- David Goggins ---------------------------------------------------
    // Traducirlo lo mata: "lleva el bote tu solo" no es "Who's gonna carry
    // the boats and the logs?".
    "Stay hard",
    "Can't hurt me",
    "Callus your mind",
    "You're only at 40%",
    "Who's gonna carry the logs",
    "Carry the boats and logs",
    "Nobody's coming. Get up.",
    "Your mind will quit first",
    "Who are you when it hurts",
    "Taking souls",
    "The cookie jar",

    // --- David Deida --------------------------------------------------
    "Way of the Superior Man",
    "Live at your edge",
    "Know your purpose",
    "Give your deepest gift",
    "Love without holding back",
    "Open your heart, always",
    "Live open, not closed",

    // --- Maxwell Maltz (Psycho-Cybernetics) -----------------------------
    "Psycho-Cybernetics",
    "Your self-image rules you",
    "21 days to a new habit",
    "You're a guided missile",
    "Aim, correct, repeat",
    "Error is just feedback",
    "Act as if, then become",

    // --- Cal Newport ----------------------------------------------------
    // Titulos de libro y nombres de sus conceptos: tal cual. "Deep Work"
    // no es "Trabajo profundo".
    "Deep Work",
    "Digital Minimalism",
    "Slow productivity",
    "So good they can't ignore",
    "Embrace boredom",
    "Attention residue",
    "Time-block your day",
    "Don't follow your passion",

    // --- Ryan Holiday -----------------------------------------------------
    // Ojo: "El obstaculo es el camino" sigue arriba, en el bloque de Marco
    // Aurelio, que es de donde Holiday lo saco.
    "The Obstacle Is the Way",
    "Ego Is the Enemy",
    "Stillness Is the Key",
    "Discipline Is Destiny",
    "Courage Is Calling",
    "Alive time or dead time",
    "Success blinds you",
    "Talk depletes us",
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
