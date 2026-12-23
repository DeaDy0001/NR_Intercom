#include "aic3204.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "aic3204";
#define ADDR 0x18

static i2c_master_dev_handle_t s_dev;
static SemaphoreHandle_t s_lock;
static int s_page = -1;
static bool s_present, s_mute;
static int s_vol = 0;
static uint32_t s_err;

bool     aic3204_present(void) { return s_present; }
uint32_t aic3204_errors(void)  { return s_err; }

static esp_err_t tx(int reg, int val)
{
    const uint8_t b[2] = { (uint8_t)reg, (uint8_t)val };
    esp_err_t e = ESP_FAIL;
    for (int i = 0; i < 4 && e != ESP_OK; i++) e = i2c_master_transmit(s_dev, b, 2, 30);
    if (e != ESP_OK) s_err++;
    return e;
}

static esp_err_t page(int p)
{
    if (p == s_page) return ESP_OK;
    const esp_err_t e = tx(0, p);
    s_page = e == ESP_OK ? p : -1;
    return e;
}

esp_err_t aic3204_write(int p, int reg, int val)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t e = page(p);
    if (e == ESP_OK) e = tx(reg, val);
    xSemaphoreGive(s_lock);
    if (e != ESP_OK) ESP_LOGE(TAG, "Schreiben S%d R%d fehlgeschlagen: %s", p, reg, esp_err_to_name(e));
    return e;
}

int aic3204_read(int p, int reg)
{
    if (!s_dev) return -1;
    const uint8_t r = (uint8_t)reg;
    uint8_t v = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t e = page(p);
    if (e == ESP_OK) e = i2c_master_transmit_receive(s_dev, &r, 1, &v, 1, 30);
    if (e != ESP_OK) s_err++;
    xSemaphoreGive(s_lock);
    return e == ESP_OK ? v : -1;
}

esp_err_t aic3204_init(i2c_master_bus_handle_t bus)
{
    s_present = false;
    s_page = -1;
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_dev) {
        const i2c_device_config_t c = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR, .scl_speed_hz = 100000 };
        const esp_err_t e = i2c_master_bus_add_device(bus, &c, &s_dev);
        if (e != ESP_OK) { s_dev = NULL; return e; }
    }
    esp_err_t e = ESP_FAIL;
    for (int i = 0; i < 5 && e != ESP_OK; i++) {
        e = i2c_master_probe(bus, ADDR, 30);
        if (e != ESP_OK) vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "TLV320AIC3204 antwortet nicht (0x18)");
        return e;
    }
    s_err = 0;
    aic3204_write(0, 1, 0x01);            // Software-Reset
    vTaskDelay(pdMS_TO_TICKS(10));

    // ---- Versorgung: AVDD kommt aus dem internen LDO (LDOIN = 3,3 V)
    aic3204_write(1, 1, 0x08);            // schwache Verbindung DVDD -> AVDD trennen, vor dem Einschalten des LDO
    aic3204_write(1, 2, 0xA9);            // LDOs auf 1,77 V, AVDD-LDO an, Analogteil noch aus
    vTaskDelay(pdMS_TO_TICKS(20));
    aic3204_write(1, 2, 0xA1);            // Analogteil an
    aic3204_write(1, 10, 0x01);           // Gleichtakt 0,9 V, LDOIN im Bereich 1,8..3,6 V
    aic3204_write(1, 71, 0x32);           // Eingangs-Kondensatoren schnell laden
    aic3204_write(1, 123, 0x05);          // Referenz sofort hochfahren (40 ms)
    vTaskDelay(pdMS_TO_TICKS(60));

    // ---- Takt: BCLK 1,536 MHz x 56 = 86,016 MHz, / (7 x 2 x 128) = 48 kHz
    aic3204_write(0, 4, 0x07);            // PLL-Eingang = BCLK, CODEC_CLKIN = PLL
    aic3204_write(0, 6, 56);              // J
    aic3204_write(0, 7, 0);               // D
    aic3204_write(0, 8, 0);
    aic3204_write(0, 5, 0x91);            // PLL an, P = 1, R = 1
    vTaskDelay(pdMS_TO_TICKS(15));
    aic3204_write(0, 11, 0x87);           // NDAC 7
    aic3204_write(0, 12, 0x82);           // MDAC 2
    aic3204_write(0, 13, 0);              // DOSR 128
    aic3204_write(0, 14, 128);
    aic3204_write(0, 18, 0x87);           // NADC 7
    aic3204_write(0, 19, 0x82);           // MADC 2
    aic3204_write(0, 20, 128);            // AOSR 128
    aic3204_write(0, 27, 0x00);           // I2S, 16 Bit, BCLK und WCLK sind Eingaenge
    aic3204_write(0, 60, 1);              // PRB_P1
    aic3204_write(0, 61, 1);              // PRB_R1

    // ---- Eingang: IN1_L mit 10 k an den linken Mikrofonverstaerker, Gegenpol = Gleichtaktspannung
    aic3204_write(1, 61, 0x00);           // PowerTune: beste Qualitaet
    aic3204_write(1, 52, 0x40);
    aic3204_write(1, 54, 0x40);
    aic3204_write(1, 55, 0x00);           // rechts nichts angeschlossen
    aic3204_write(1, 57, 0x00);
    aic3204_write(1, 58, 0x7C);           // offene Eingaenge auf Gleichtakt halten
    aic3204_write(1, 59, 0x00);           // links 0 dB, wird unten gesetzt
    aic3204_write(1, 60, 0x80);
    aic3204_write(0, 81, 0xC0);           // ADC einmal ein und aus: sonst kann die erste Aufnahme stumm bleiben
    aic3204_write(0, 81, 0x00);
    aic3204_write(0, 81, 0x80);           // linker ADC an
    aic3204_write(0, 83, 0x00);           // 0 dB
    aic3204_write(0, 82, 0x08);           // links laut, rechts stumm

    // ---- Ausgang: DAC links/rechts -> LOL/LOR
    aic3204_write(0, 64, 0x0C);           // stumm, bis alles laeuft
    aic3204_write(0, 65, 0x81);           // -63,5 dB
    aic3204_write(0, 66, 0x81);
    aic3204_write(1, 3, 0x00);            // PowerTune
    aic3204_write(1, 4, 0x00);
    aic3204_write(1, 14, 0x08);
    aic3204_write(1, 15, 0x08);
    aic3204_write(1, 18, 0x00);           // 0 dB, nicht stumm
    aic3204_write(1, 19, 0x00);
    aic3204_write(1, 9, 0x0C);            // LOL, LOR an
    aic3204_write(0, 63, 0xD4);           // beide DAC an, weiche Lautstaerkeaenderung
    s_mute = false;
    s_present = s_err == 0;
    ESP_LOGI(TAG, "TLV320AIC3204 eingestellt (48 kHz, Takt aus BCLK)%s", s_present ? "" : " - ABER mit Schreibfehlern!");
    return s_present ? ESP_OK : ESP_FAIL;
}

esp_err_t aic3204_set_mic_gain(int db)
{
    if (db < 0) db = 0;
    if (db > 47) db = 47;
    return aic3204_write(1, 59, db * 2);  // 0,5-dB-Schritte
}

static esp_err_t apply_mute(void)
{
    const esp_err_t e = aic3204_write(0, 82, s_mute ? 0x88 : 0x08);
    const esp_err_t e2 = aic3204_write(0, 64, s_mute || s_vol <= 0 ? 0x0C : 0x00);
    return e != ESP_OK ? e : e2;
}

esp_err_t aic3204_set_hp_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    s_vol = percent;
    // 1 % = -57 dB ... 100 % = 0 dB, in 0,5-dB-Schritten
    const int half_db = percent ? -((100 - percent) * 114 / 99) : -127;
    aic3204_write(0, 65, half_db & 0xFF);
    aic3204_write(0, 66, half_db & 0xFF);
    return apply_mute();
}

esp_err_t aic3204_mute(bool on)
{
    s_mute = on;
    return apply_mute();
}
