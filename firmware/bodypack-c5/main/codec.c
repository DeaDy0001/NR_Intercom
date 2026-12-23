#include "codec.h"
#include <stdio.h>
#include "hw.h"
#include "wm8960.h"
#include "aic3204.h"
#include "settings.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

const char *codec_name(void)    { return hw_is_board() ? "TLV320AIC3204" : "WM8960"; }
bool        codec_present(void) { return hw_is_board() ? aic3204_present() : wm8960_present(); }
uint32_t    codec_errors(void)  { return hw_is_board() ? aic3204_errors() : wm8960_write_errors(); }

esp_err_t codec_set_mic(int src, int pga_db, int boost)
{
    if (!hw_is_board()) return wm8960_set_mic(src, pga_db, boost);
    // Traegerplatine: ein Mikrofoneingang, Verstaerkung = PGA + Boost (0..47 dB)
    static const int BOOST[4] = { 0, 13, 20, 29 };
    return aic3204_set_mic_gain(pga_db + BOOST[boost & 3]);
}

esp_err_t codec_set_hp_volume(int percent)
{
    return hw_is_board() ? aic3204_set_hp_volume(percent) : wm8960_set_hp_volume(percent);
}

void codec_mute(bool on)
{
    if (hw_is_board() && aic3204_present()) aic3204_mute(on);
}

esp_err_t codec_init(i2c_master_bus_handle_t bus)
{
    esp_err_t e;
    if (!hw_is_board()) {
        e = wm8960_init(bus);
        if (e != ESP_OK) return e;
        codec_set_mic(g_set.mic, g_set.pga_db, g_set.boost);
        return codec_set_hp_volume(g_set.hp_vol);
    }
    // Der Codec haengt mit seiner Versorgung an den +5 V: Reset halten, bis sie steht
    hw_headphone(false);
    hw_codec_reset(true);
    vTaskDelay(pdMS_TO_TICKS(10));
    e = hw_analog(true);
    if (e != ESP_OK) return e;
    vTaskDelay(pdMS_TO_TICKS(100));
    hw_codec_reset(false);
    vTaskDelay(pdMS_TO_TICKS(10));
    e = aic3204_init(bus);
    if (e != ESP_OK) {                          // Fehler: Analogteil wieder aus, nichts unter Spannung lassen
        hw_codec_reset(true);
        hw_analog(false);
        return e;
    }
    codec_set_mic(g_set.mic, g_set.pga_db, g_set.boost);
    codec_set_hp_volume(g_set.hp_vol);
    vTaskDelay(pdMS_TO_TICKS(500));             // Ausgaenge einschwingen lassen, dann erst den Verstaerker an (kein Knacken)
    return hw_headphone(true);
}

void codec_print_diag(void)
{
    if (!hw_is_board()) return;
    if (!aic3204_present()) {
        printf("U9 Codec     : NICHT BEREIT (0x18), Fehler %lu -> +5 V, -5 V und 3,3 V analog messen, dann 'codec'\n",
               (unsigned long)aic3204_errors());
        return;
    }
    const int adc = aic3204_read(0, 36), dac = aic3204_read(0, 37), ldo = aic3204_read(1, 2);
    printf("U9 Codec     : ok, ADC %s, DAC links %s / rechts %s, LDO %s (0x%02X), Fehler %lu\n",
           adc >= 0 && (adc & 0x40) ? "laeuft" : "STEHT (Takt?)", dac >= 0 && (dac & 0x80) ? "laeuft" : "STEHT",
           dac >= 0 && (dac & 0x08) ? "laeuft" : "STEHT", ldo >= 0 && !(ldo & 0x06) ? "ok" : "UEBERLAST", ldo & 0xFF,
           (unsigned long)aic3204_errors());
}
