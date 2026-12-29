#pragma once
#include "esp_http_server.h"
// Pantalla OLED de 128x64 por I2C conectada a la placa (compilar.sh oled).
void oledStart();
void oledRegister(httpd_handle_t h);      // /api/oled: sus ajustes
