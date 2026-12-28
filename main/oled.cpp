// SPDX-License-Identifier: GPL-2.0-or-later
// Pantalla OLED de 128x64 en los pines I2C de la placa: SSD1306 ("tipo 3") o SH1106 ("tipo 6"), como en MMDVM.ini.
// No depende del modem: ensena la misma actividad que el panel web.
#include "oled.h"
#include "sdkconfig.h"
#include "net.h"
#include "cJSON.h"
#if CONFIG_MMDVM_OLED
#include "oled_draw.h"
#include "modem.h"
#include "names.h"
#include "listen.h"
#include "port.h"
#include "driver/i2c_master.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "modem.h"
#include <cstdio>

static uint8_t s_type, s_sda = 8, s_scl = 9, s_flip;
static i2c_master_dev_handle_t s_dev;
static bool s_found;

// Pines que se pueden usar: fuera los de arranque, USB, flash, PSRAM y consola.
static bool pin(int p) { return (p >= 1 && p <= 18 && p != 3) || p == 21 || (p >= 38 && p <= 42) || p == 47; }
static void load() {
	nvs_handle_t h; if (nvs_open(netNs(), NVS_READONLY, &h) != ESP_OK) return;
	uint8_t v;
	if (nvs_get_u8(h, "oled", &v) == ESP_OK) s_type = v == 3 || v == 6 ? v : 0;
	if (nvs_get_u8(h, "oledsda", &v) == ESP_OK && pin(v)) s_sda = v;
	if (nvs_get_u8(h, "oledscl", &v) == ESP_OK && pin(v)) s_scl = v;
	if (nvs_get_u8(h, "oledflip", &v) == ESP_OK) s_flip = v != 0;
	nvs_close(h);
}

static bool send(uint8_t control, const uint8_t* d, size_t n) {
	uint8_t b[129]; b[0] = control; std::memcpy(b + 1, d, n);
	return i2c_master_transmit(s_dev, b, n + 1, 100) == ESP_OK;
}
static bool init() {
	i2c_master_bus_config_t bc = {}; bc.i2c_port = -1; bc.sda_io_num = gpio_num_t(s_sda); bc.scl_io_num = gpio_num_t(s_scl);
	bc.clk_source = I2C_CLK_SRC_DEFAULT; bc.glitch_ignore_cnt = 7; bc.flags.enable_internal_pullup = true;
	i2c_master_bus_handle_t bus; if (i2c_new_master_bus(&bc, &bus) != ESP_OK) return false;
	int addr = i2c_master_probe(bus, 0x3C, 100) == ESP_OK ? 0x3C : i2c_master_probe(bus, 0x3D, 100) == ESP_OK ? 0x3D : 0;
	if (!addr) { i2c_del_master_bus(bus); return false; }
	i2c_device_config_t dc = {}; dc.dev_addr_length = I2C_ADDR_BIT_LEN_7; dc.device_address = uint16_t(addr); dc.scl_speed_hz = 400000;
	if (i2c_master_bus_add_device(bus, &dc, &s_dev) != ESP_OK) { i2c_del_master_bus(bus); return false; }
	const uint8_t c[] = { 0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
		uint8_t(s_flip ? 0xA0 : 0xA1), uint8_t(s_flip ? 0xC0 : 0xC8), 0xDA, 0x12, 0x81, 0x7F, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6 };
	const uint8_t c3[] = { 0x8D, 0x14, 0x20, 0x02 };      // SSD1306: bomba de carga y direccionamiento por paginas
	const uint8_t c6[] = { 0xAD, 0x8B };                  // SH1106: convertidor interno
	const uint8_t on = 0xAF;
	return send(0, c, sizeof c) && (s_type == 6 ? send(0, c6, sizeof c6) : send(0, c3, sizeof c3)) && send(0, &on, 1);
}
static bool show(const Screen& s) {
	const int off = s_type == 6 ? 2 : 0;      // el SH1106 tiene 132 columnas y se ven las del centro
	bool ok = true;
	for (int p = 0; p < 8 && ok; p++) {
		const uint8_t c[] = { uint8_t(0xB0 + p), uint8_t(off & 15), uint8_t(0x10 | (off >> 4)) };
		ok = send(0, c, sizeof c) && send(0x40, s.fb[p], 128);
	}
	return ok;
}

static std::string ip() {
	esp_netif_t* n = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"); esp_netif_ip_info_t i = {}; char b[24];
	if (n && esp_netif_get_ip_info(n, &i) == ESP_OK && i.ip.addr) { snprintf(b, sizeof b, IPSTR, IP2STR(&i.ip)); return b; }
	return "WiFi 192.168.4.1";
}
// Lo que hay que ensenar: quien habla ahora o hace menos de 5 s y, si no, el estado del hotspot.
static View view() {
	View v; const unsigned now = unsigned(esp_timer_get_time() / 1000000);
	Activity last = {}; bool have = false;
	activitySnapshot([&](const Activity& a) {      // de mas nueva a mas vieja: manda la que este en el aire
		const bool recent = !a.active && now - (a.startS + a.durS) < 5;
		if ((a.active && !last.active) || (!have && recent)) { last = a; have = true; }
	});
	if (have) {
		v.on = true; v.mode = last.mode; v.slot = last.slot; v.rf = last.origin[0] == 'R'; v.dst = last.dst; v.src = last.src;
		v.secs = last.active ? now - last.startS : last.durS;
		std::string call, name;
		if (nameGet(last.src, !strcmp(last.mode, "NXDN"), call, name)) { v.src = call; v.name = name; }
		if (last.ta[0]) v.name = last.ta;
		return v;
	}
	Station st = stationGet(); v.call = st.call; uint32_t id = 0; if (v.call.empty()) listenOwner(v.call, id);
	v.links = listenLinks(); v.ip = ip();
	if (modemOn() && st.rx) { char b[24]; snprintf(b, sizeof b, "%.4f MHz", st.rx / 1e6); v.info = b; }
	return v;
}

static void task(void*) {
	if (!init()) { printf("### OLED: no responde en SDA %u, SCL %u\n", s_sda, s_scl); vTaskDelete(nullptr); }
	s_found = true; printf("### OLED %s en SDA %u, SCL %u\n", s_type == 6 ? "SH1106" : "SSD1306", s_sda, s_scl);
	static Screen s, old; bool first = true;
	for (;;) {
		drawView(s, view());
		if ((first || std::memcmp(s.fb, old.fb, sizeof s.fb)) && show(s)) { old = s; first = false; }
		vTaskDelay(pdMS_TO_TICKS(300));
	}
}
void oledStart() { load(); if (s_type) xTaskCreatePinnedToCore(task, "oled", 4096, nullptr, 3, nullptr, 0); }

static esp_err_t get(httpd_req_t* r) {
	if (!netAuth(r)) return ESP_OK; char b[96];
	snprintf(b, sizeof b, "{\"type\":%u,\"sda\":%u,\"scl\":%u,\"flip\":%u,\"found\":%s}", s_type, s_sda, s_scl, s_flip, s_found ? "true" : "false");
	httpd_resp_set_type(r, "application/json"); httpd_resp_set_hdr(r, "Cache-Control", "no-store"); return httpd_resp_sendstr(r, b);
}
static esp_err_t set(httpd_req_t* r) {
	if (!netAuth(r)) return ESP_OK; char b[128] = {}; size_t n = 0;
	if (r->content_len >= sizeof b) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Datos no validos");
	while (n < r->content_len) { int k = httpd_req_recv(r, b + n, r->content_len - n); if (k <= 0) return ESP_FAIL; n += k; }
	cJSON* j = cJSON_Parse(b); auto num = [&](const char* k, int d) { const cJSON* v = cJSON_GetObjectItem(j, k); return cJSON_IsNumber(v) ? v->valueint : d; };
	const int type = num("type", s_type), sda = num("sda", s_sda), scl = num("scl", s_scl), flip = num("flip", s_flip); const bool json = j; cJSON_Delete(j);
	if (!json || (type != 0 && type != 3 && type != 6)) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Datos no validos");
	if (!pin(sda) || !pin(scl) || sda == scl) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Esos pines no sirven para la pantalla");
	if (type && (modemScreenPin(sda) || modemScreenPin(scl))) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "La Nextion y la OLED no pueden usar los mismos pines");
	nvs_handle_t h; esp_err_t e = nvs_open(netNs(), NVS_READWRITE, &h);
	if (e == ESP_OK) { e = nvs_set_u8(h, "oled", type); if (e == ESP_OK) e = nvs_set_u8(h, "oledsda", sda); if (e == ESP_OK) e = nvs_set_u8(h, "oledscl", scl); if (e == ESP_OK) e = nvs_set_u8(h, "oledflip", flip != 0); if (e == ESP_OK) e = nvs_commit(h); nvs_close(h); }
	if (e != ESP_OK) return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "No se pudo guardar; prueba otra vez");
	httpd_resp_sendstr(r, "ok"); vTaskDelay(pdMS_TO_TICKS(500)); esp_restart(); return ESP_OK;
}
void oledRegister(httpd_handle_t h) { const httpd_uri_t u[] = { {"/api/oled", HTTP_GET, get, nullptr}, {"/api/oled", HTTP_POST, set, nullptr} }; for (auto& x : u) httpd_register_uri_handler(h, &x); }
#else
void oledStart() {}
void oledRegister(httpd_handle_t) {}      // sin OLED en el firmware no hay /api/oled y la web no la ofrece
#endif
