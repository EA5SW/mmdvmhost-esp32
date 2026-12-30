#pragma once
#include "esp_http_server.h"
#include <cstdint>
// Modem MMDVM de verdad: sus ajustes y el fichero con el que arranca MMDVMHost.
bool modemDuplex();                        // modem duplex: los dos slots de DMR a la vez
bool modemOn();                            // hay modem configurado: las redes se unen a la radio
struct ModemRf { uint32_t rx, tx; unsigned cc; };
ModemRf modemRf();                         // frecuencias y codigo de color, para darse de alta en las redes DMR
bool modemScreenPin(int p);                 // pin que ya usa la Nextion
bool modemOnUsb();                        // el modem esta puesto y va por USB
void modemInit();
const char* modemIni();                    // escribe el .ini si hace falta y dice cual usar
void modemRegister(httpd_handle_t h);
