#pragma once
#include "esp_http_server.h"
// Menos calor: velocidad del procesador y potencia del WiFi. Se aplican al momento.
void powerStart();                          // lo guardado, con la WiFi ya arrancada
void powerRegister(httpd_handle_t h);       // /api/power
