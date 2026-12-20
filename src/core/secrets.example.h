#pragma once

// =====================================================================
// PLANTILLA. Copiar a src/core/secrets.h y rellenar con los valores
// reales. secrets.h esta en .gitignore y NO se versiona.
//
//     cp src/core/secrets.example.h src/core/secrets.h
//
// Motivo: el repo ../wake-up-system tiene la contrasena de Wi-Fi y las
// credenciales de SinricPro en claro dentro de un config.h committeado a un
// remoto publico. No repetir eso aqui.
// =====================================================================

#define WIFI_SSID "mi-ssid"
#define WIFI_PASSWORD "mi-password"

// IP del ESP32 que corre WLED. Hoy es dinamica por DHCP (ver D1 en
// CLAUDE.md); idealmente reservarla en el router antes de confiar en esto.
#define WLED_HOST "192.168.0.248"

// IP del Divoom Times Frame. Tambien conviene reservarla.
#define FRAME_HOST "192.168.0.0"

// --- OTA (actualizacion de firmware por Wi-Fi) ---
// Sin esto, cualquiera en la LAN puede reflashear la placa. No dejarlo vacio.
#define OTA_PASSWORD "cambiame"
