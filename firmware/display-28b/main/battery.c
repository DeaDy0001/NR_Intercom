// Akkuspannung am Akku-Anschluss des Display-Boards: BAT_ADC = GPIO4, Teiler 200k / 100k (1:3).
// Auf der Traegerplatine ist GPIO4 die INT-Leitung des TCA9555, dann gibt es hier keine Messung
// (der Akku haengt dort am Bodypack, nicht am Display).
#include "battery.h"
#include "board.h"
#include "sdkconfig.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"

static const char *TAG = "battery";

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static adc_channel_t s_chan;
static bool s_ok;
static i2c_master_dev_handle_t s_gauge;    // MAX17048, NULL = nicht vorhanden

static bool gauge_read(uint8_t reg, unsigned *v)
{
    uint8_t b[2];
    if (i2c_master_transmit_receive(s_gauge, &reg, 1, b, 2, 20) != ESP_OK) return false;
    *v = (unsigned)b[0] << 8 | b[1];
    return true;
}

bool battery_gauge_init(void)
{
    // Der MAX17048 wird direkt aus dem Akku versorgt: ohne Akku kann er fehlen
    if (i2c_master_probe(board_i2c(), 0x36, 50) != ESP_OK) {
        ESP_LOGW(TAG, "MAX17048 (0x36) antwortet nicht: kein Akku?");
        return false;
    }
    const i2c_device_config_t dc = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x36, .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(board_i2c(), &dc, &s_gauge) != ESP_OK) { s_gauge = NULL; return false; }
    ESP_LOGI(TAG, "Akku-Anzeige: MAX17048");
    return true;
}

bool battery_init(void)
{
    adc_unit_t unit;
    if (adc_oneshot_io_to_channel(CONFIG_NRD_BAT_ADC_GPIO, &unit, &s_chan) != ESP_OK) return false;
    adc_oneshot_unit_init_cfg_t ucfg = { .unit_id = unit };
    if (adc_oneshot_new_unit(&ucfg, &s_adc) != ESP_OK) return false;
    adc_oneshot_chan_cfg_t ccfg = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_oneshot_config_channel(s_adc, s_chan, &ccfg) != ESP_OK) return false;
    adc_cali_curve_fitting_config_t cal = { .unit_id = unit, .chan = s_chan, .atten = ADC_ATTEN_DB_12,
                                            .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_cali_create_scheme_curve_fitting(&cal, &s_cali) != ESP_OK) {
        ESP_LOGW(TAG, "keine ADC-Kalibrierung, Werte ungenauer");
        s_cali = NULL;
    }
    s_ok = true;
    return true;
}

void battery_deinit(void)
{
    if (!s_ok) return;
    s_ok = false;
    if (s_cali) { adc_cali_delete_scheme_curve_fitting(s_cali); s_cali = NULL; }
    adc_oneshot_del_unit(s_adc);
    s_adc = NULL;
}

int battery_mv(void)
{
    if (s_gauge) {
        unsigned v;
        return gauge_read(0x02, &v) ? (int)(v * 5 / 64) : -1;      // VCELL: 78,125 uV je Schritt
    }
    if (!s_ok) return -1;
    int sum = 0, n = 0;
    for (int i = 0; i < 16; i++) {
        int raw, mv;
        if (adc_oneshot_read(s_adc, s_chan, &raw) != ESP_OK) continue;
        if (s_cali && adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) sum += mv;
        else sum += raw * 3100 / 4095;
        n++;
    }
    return n ? 3 * sum / n : -1;   // Teiler 1:3
}

int battery_percent(void)
{
    if (s_gauge) {
        unsigned v;
        if (!gauge_read(0x04, &v)) return -1;                       // SOC: 1/256 %
        const int p = (int)(v + 128) / 256;
        return p > 100 ? 100 : p;
    }
    // Ruhespannungskennlinie Li-Ionen (grob)
    static const int mv_tab[] = { 3300, 3500, 3600, 3700, 3750, 3800, 3870, 3950, 4050, 4150, 4200 };
    const int mv = battery_mv();
    if (mv < 2500) return -1;      // kein Akku angeschlossen
    if (mv <= mv_tab[0]) return 0;
    for (int i = 1; i < 11; i++) {
        if (mv <= mv_tab[i]) return (i - 1) * 10 + (mv - mv_tab[i - 1]) * 10 / (mv_tab[i] - mv_tab[i - 1]);
    }
    return 100;
}
