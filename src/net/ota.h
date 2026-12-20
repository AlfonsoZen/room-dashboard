#pragma once

// Actualizacion de firmware por Wi-Fi (ArduinoOTA), para no depender del
// cable. Funciona sin tocar particiones: el esquema default.csv ya trae
// otadata + app0 + app1, y el binario ocupa ~72% de una de las dos.
//
// Subir desde PlatformIO:
//     export OTA_PASSWORD=...          (el mismo de secrets.h)
//     pio run -e ota -t upload
//
// Autenticado con OTA_PASSWORD: sin eso, cualquiera en la LAN podria
// reflashear la placa.

// Arranca el servicio. Llamar solo con Wi-Fi ya conectado.
void ota_begin();

// Bombea el servicio. Durante una subida, esta llamada es la que escribe la
// flash, asi que hay que invocarla seguido (ver NET_PUMP_INTERVAL_MS).
void ota_handle();

// Lo usa la subida por HTTP (status_server) para marcar la bandera, ya que
// esa ruta no pasa por ArduinoOTA.
void ota_set_in_progress(bool v);

// true mientras hay una subida en curso. task_dashboard lo consulta para
// dejar de hablarle al marco y no robarle tiempo de red a la actualizacion.
bool ota_in_progress();
