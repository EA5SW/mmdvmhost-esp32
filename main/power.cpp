// SPDX-License-Identifier: GPL-2.0-or-later
// Menos calor: velocidad del procesador y potencia maxima del WiFi. De fabrica, las dos al maximo.
#include "power.h"
#include "net.h"
#include "cJSON.h"
#include "esp_pm.h"
#include "esp_wifi.h"
#include "nvs.h"
#include <cstdio>

// Por debajo de 160 MHz MMDVMHost no llega a tiempo. La potencia va en cuartos de dBm: 20, 17, 14, 11 y 8,5 dBm.
static uint8_t s_mhz = 240, s_tx = 80;
static bool mhzOk(int v) { return v == 160 || v == 240; }
static bool txOk(int v) { return v == 80 || v == 68 || v == 56 || v == 44 || v == 34; }
static bool apply() {
	esp_pm_config_t c = {}; c.max_freq_mhz = c.min_freq_mhz = s_mhz;      // fija, sin bajar ni dormir sola
	const esp_err_t a = esp_pm_configure(&c), b = esp_wifi_set_max_tx_power(int8_t(s_tx));
	printf("### CPU a %u MHz (%s), WiFi a %.1f dBm (%s)\n", s_mhz, esp_err_to_name(a), s_tx / 4.0, esp_err_to_name(b));
	return a == ESP_OK && b == ESP_OK;
}
void powerStart() {
	nvs_handle_t h; uint8_t v;
	if (nvs_open(netNs(), NVS_READONLY, &h) == ESP_OK) { if (nvs_get_u8(h, "cpumhz", &v) == ESP_OK && mhzOk(v)) s_mhz = v; if (nvs_get_u8(h, "wifitx", &v) == ESP_OK && txOk(v)) s_tx = v; nvs_close(h); }
	apply();
}
static esp_err_t get(httpd_req_t* r) {
	if (!netAuth(r)) return ESP_OK; char b[48]; snprintf(b, sizeof b, "{\"mhz\":%u,\"tx\":%u}", s_mhz, s_tx);
	httpd_resp_set_type(r, "application/json"); httpd_resp_set_hdr(r, "Cache-Control", "no-store"); return httpd_resp_sendstr(r, b);
}
static esp_err_t set(httpd_req_t* r) {
	if (!netAuth(r)) return ESP_OK; char b[64] = {}; size_t n = 0;
	if (r->content_len >= sizeof b) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Datos no validos");
	while (n < r->content_len) { int k = httpd_req_recv(r, b + n, r->content_len - n); if (k <= 0) return ESP_FAIL; n += k; }
	cJSON* j = cJSON_Parse(b); const cJSON *m = cJSON_GetObjectItem(j, "mhz"), *t = cJSON_GetObjectItem(j, "tx");
	const int mhz = cJSON_IsNumber(m) ? m->valueint : -1, tx = cJSON_IsNumber(t) ? t->valueint : -1; cJSON_Delete(j);
	if (!mhzOk(mhz) || !txOk(tx)) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Datos no validos");
	nvs_handle_t h; esp_err_t e = nvs_open(netNs(), NVS_READWRITE, &h);
	if (e == ESP_OK) { e = nvs_set_u8(h, "cpumhz", uint8_t(mhz)); if (e == ESP_OK) e = nvs_set_u8(h, "wifitx", uint8_t(tx)); if (e == ESP_OK) e = nvs_commit(h); nvs_close(h); }
	if (e != ESP_OK) return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "No se pudo guardar; prueba otra vez");
	s_mhz = uint8_t(mhz); s_tx = uint8_t(tx);
	if (!apply()) return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Guardado, pero no se ha podido aplicar; reinicia la placa");
	return httpd_resp_sendstr(r, "ok");
}
void powerRegister(httpd_handle_t h) { const httpd_uri_t u[] = { {"/api/power", HTTP_GET, get, nullptr}, {"/api/power", HTTP_POST, set, nullptr} }; for (auto& x : u) httpd_register_uri_handler(h, &x); }
