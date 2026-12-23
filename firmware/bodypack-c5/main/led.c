// WS2812-RGB-LED ueber RMT (ohne externe Komponente)
#include "led.h"
#include <string.h>
#include <stdbool.h>
#include "driver/rmt_tx.h"
#include "esp_log.h"

#define RMT_RES_HZ 10000000   // 0,1 us pro Tick

static rmt_channel_handle_t s_chan, s_chain;
static rmt_encoder_handle_t s_enc, s_chain_enc;

static esp_err_t open_ch(int gpio, rmt_channel_handle_t *ch, rmt_encoder_handle_t *en)
{
    rmt_tx_channel_config_t cfg = {
        .gpio_num = gpio,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RES_HZ,
        .mem_block_symbols = 48,
        .trans_queue_depth = 2,
    };
    esp_err_t err = rmt_new_tx_channel(&cfg, ch);
    if (err != ESP_OK) return err;
    rmt_bytes_encoder_config_t enc = {
        .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },   // 0,3 us / 0,9 us
        .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },   // 0,9 us / 0,3 us
        .flags.msb_first = 1,
    };
    err = rmt_new_bytes_encoder(&enc, en);
    if (err != ESP_OK) return err;
    return rmt_enable(*ch);
}

esp_err_t led_init(int gpio)       { return open_ch(gpio, &s_chan, &s_enc); }
esp_err_t led_chain_init(int gpio) { return open_ch(gpio, &s_chain, &s_chain_enc); }

void led_chain_set(const uint8_t rgb[4][3])
{
    static uint8_t grb[12], last[12];
    static bool sent;
    if (!s_chain) return;
    for (int i = 0; i < 4; i++) {
        grb[3 * i] = rgb[i][1]; grb[3 * i + 1] = rgb[i][0]; grb[3 * i + 2] = rgb[i][2];
    }
    if (sent && !memcmp(grb, last, sizeof(grb))) return;      // nur bei Aenderung senden
    rmt_transmit_config_t tc = { .loop_count = 0 };
    if (rmt_transmit(s_chain, s_chain_enc, grb, sizeof(grb), &tc) != ESP_OK) return;
    rmt_tx_wait_all_done(s_chain, 10);
    memcpy(last, grb, sizeof(grb));
    sent = true;
}

void led_set(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_chan) return;
    static uint8_t grb[3];
    grb[0] = g; grb[1] = r; grb[2] = b;
    rmt_transmit_config_t tc = { .loop_count = 0 };
    if (rmt_transmit(s_chan, s_enc, grb, sizeof(grb), &tc) == ESP_OK) {
        rmt_tx_wait_all_done(s_chan, 10);
    }
}
