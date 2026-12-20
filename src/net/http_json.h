#pragma once

#include <Arduino.h>

// Cliente HTTP minimo para las dos APIs locales de este proyecto.
//
// Particularidad del marco: su API local espera un **GET con body JSON**.
// Es poco ortodoxo (muchos proxies descartan el body de un GET) pero contra
// el aparato directo funciona. HTTPClient del core 2.0.17 lo soporta via
// la sobrecarga sendRequest(const char *type, String payload)
// -- verificado en HTTPClient.h:220 del framework instalado.

// Hace la request y deja el cuerpo de la respuesta en `out_body`.
// Devuelve true solo si el codigo HTTP fue 2xx.
//
// `method` es "GET" o "POST". `body` vacio manda la request sin cuerpo.
// Aplica HTTP_MAX_RETRIES con backoff antes de rendirse.
bool http_json(const char *host,
               uint16_t port,
               const char *path,
               const char *method,
               const String &body,
               String *out_body);

// Azucar para el marco: GET con body JSON a http://FRAME_HOST:9000/divoom_api.
//
// Valida DOS cosas, no una: que el HTTP sea 2xx **y** que el ReturnCode del
// cuerpo sea 0. MEDIDO el 2026-12-19 contra la unidad real: el marco contesta
// HTTP 200 con {"ReturnCode": 0} incluso para comandos que claramente no
// implementa (Channel/GetAllConf y Device/GetDeviceTime devuelven "ok" con
// payload vacio). Asi que un 2xx NO prueba que el comando hizo algo; un
// ReturnCode distinto de 0 si prueba que fallo.
bool frame_command(const String &json, String *out_body = nullptr);
