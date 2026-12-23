#include "keys.h"
#include "board.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "link.h"
#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "keys";

QueueHandle_t g_key_q;
static i2c_master_dev_handle_t s_dev;
static SemaphoreHandle_t s_sem;
static bool s_present;
static volatile int s_cnt[2];
static volatile unsigned s_port;
static char s_mode[28] = "nicht angeschlossen";

bool keys_present(void) { return s_present; }
const char *keys_mode(void) { return s_mode; }

void keys_raw(int *e1, int *e2, unsigned *port)
{
    *e1 = s_cnt[0]; *e2 = s_cnt[1]; *port = s_port;
}

static void IRAM_ATTR on_int(void *arg)
{
    BaseType_t hp = pdFALSE;
    xSemaphoreGiveFromISR(s_sem, &hp);
    if (hp) portYIELD_FROM_ISR();
}

static bool read_port(unsigned *v)
{
    const uint8_t reg = 0x00;
    uint8_t b[2];
    if (i2c_master_transmit_receive(s_dev, &reg, 1, b, 2, 20) != ESP_OK) return false;
    *v = b[0] | (b[1] << 8);
    return true;
}

static void send(key_type_t t, int v)
{
    const key_ev_t e = { t, v };
    xQueueSend(g_key_q, &e, 0);
}

static void keys_task(void *arg)
{
    // Gray-Code-Tabelle: [alt << 2 | neu] -> Schritt
    static const int8_t QDEC[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };
    static const key_type_t T_TURN[2] = { KEY_ENC1_TURN, KEY_ENC2_TURN }, T_PRESS[3] = { KEY_ENC1_PRESS, KEY_ENC2_PRESS, KEY_PWR },
                            T_LONG[3] = { KEY_ENC1_LONG, KEY_ENC2_LONG, KEY_PWR_LONG };
    static const uint8_t BTN_BIT[3] = { 2, 5, 6 };
    unsigned last = 0xFFFF;
    int acc[2] = { 0, 0 };
    int64_t t_down[3] = { 0, 0, 0 };
    bool is_long[3] = { false, false, false };
    // Beim Einschalten ist die Ein/Aus-Taste noch gedrueckt: alles, was jetzt gehalten wird, zaehlt erst nach dem Loslassen
    bool ignore[3];
    for (int i = 0; i < 10 && !read_port(&last); i++) vTaskDelay(pdMS_TO_TICKS(5));
    for (int b = 0; b < 3; b++) ignore[b] = !((last >> BTN_BIT[b]) & 1);
    while (1) {
        xSemaphoreTake(s_sem, pdMS_TO_TICKS(20));
        unsigned v;
        if (!read_port(&v)) continue;
        s_port = v;
        const int64_t now = esp_timer_get_time();
        for (int e = 0; e < 2; e++) {
            const int sh = e * 3, o = (last >> sh) & 3, n = (v >> sh) & 3;
            if (o == n) continue;
            // A = Bit 0, B = Bit 1
            int d = QDEC[(((o & 1) << 1 | (o >> 1)) << 2) | ((n & 1) << 1 | (n >> 1))];
#if CONFIG_NRD_ENC_INVERT
            d = -d;
#endif
            acc[e] += d;
            s_cnt[e] += d;
            if (acc[e] >= CONFIG_NRD_ENC_STEPS_PER_DETENT) { acc[e] = 0; send(T_TURN[e], +1); }
            else if (acc[e] <= -CONFIG_NRD_ENC_STEPS_PER_DETENT) { acc[e] = 0; send(T_TURN[e], -1); }
            if (n == 3) acc[e] = 0;                       // Ruhelage: Zaehlfehler nicht mitschleppen
        }
        for (int b = 0; b < 3; b++) {                     // Taster schalten nach GND
            const bool down = !((v >> BTN_BIT[b]) & 1), was = !((last >> BTN_BIT[b]) & 1);
            if (ignore[b]) { if (!down) ignore[b] = false; continue; }
            if (down && !was) { t_down[b] = now; is_long[b] = false; }
            else if (down && !is_long[b] && now - t_down[b] > (b == 2 ? 2000000 : 600000))   // Ein/Aus: 2 s
                { is_long[b] = true; send(T_LONG[b], 1); }
            else if (!down && was && !is_long[b] && now - t_down[b] > 25000) send(T_PRESS[b], 1);
            // Ausschalten erst beim Loslassen: eine noch gedrueckte Taste wuerde den Lader (QON) sofort wieder einschalten
            else if (b == 2 && !down && was && is_long[b]) send(KEY_PWR_LONG, 0);
        }
        last = v;
    }
}

bool keys_init(void)
{
    g_key_q = xQueueCreate(16, sizeof(key_ev_t));
    // Traegerplatine: 0x27. Ein TCA9555-Modul im Testaufbau darf auch auf 0x21..0x26 stehen.
    // 0x20 geht nicht: dort sitzt der TCA9554 des Display-Boards.
    int addr = -1;
    if (i2c_master_probe(board_i2c(), CONFIG_NRD_EXP_ADDR, 50) == ESP_OK) addr = CONFIG_NRD_EXP_ADDR;
    for (int a = 0x21; addr < 0 && a <= 0x27; a++) {
        if (a != CONFIG_NRD_EXP_ADDR && i2c_master_probe(board_i2c(), a, 20) == ESP_OK) addr = a;
    }
    if (addr < 0) {
        ESP_LOGI(TAG, "kein TCA9555 an 0x21..0x27: keine Drehgeber, Bedienung nur ueber Touch");
        return false;
    }
    const i2c_device_config_t dc = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = (uint16_t)addr,
                                     .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(board_i2c(), &dc, &s_dev) != ESP_OK) return false;
    s_sem = xSemaphoreCreateBinary();
    const gpio_config_t io = { .pin_bit_mask = BIT64(CONFIG_NRD_EXP_INT_GPIO), .mode = GPIO_MODE_INPUT,
                               .pull_up_en = GPIO_PULLUP_ENABLE, .intr_type = GPIO_INTR_NEGEDGE };
    gpio_config(&io);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(CONFIG_NRD_EXP_INT_GPIO, on_int, NULL);
    xTaskCreate(keys_task, "keys", 3072, NULL, 7, NULL);
    s_present = true;
    snprintf(s_mode, sizeof(s_mode), "TCA9555 an 0x%02X", addr);
    ESP_LOGI(TAG, "Drehgeber: TCA9555 an 0x%02X, INT an GPIO%d", addr, CONFIG_NRD_EXP_INT_GPIO);
    return true;
}

// ---------------------------------------------------------------- Testaufbau: ein Drehgeber direkt
#define DIR_CLK 4                 // Stiftleiste Pin 19
#define DIR_DT  0                 // Stiftleiste Pin 18 (BOOT: der KY-040 haelt ihn in Ruhe hoch)

static pcnt_unit_handle_t s_pcnt;
static volatile bool s_rsw;       // Taster am C5 gedrueckt (aus der UART)

static void on_remote_key(bool down) { s_rsw = down; }

bool keys_probe_direct(int (*read_gp4_mv)(void))
{
    // GP4 hat auf dem Board 200 k vom Akku und 100 k nach GND: ohne Drehgeber hoechstens ca. 1,4 V am Pin
    // (gemessen x3 = 4,3 V). Der 10-k-Pull-up des KY-040 hebt ihn auf ca. 3 V (x3 = 9 V).
    for (int i = 0; i < 10; i++) {
        if (read_gp4_mv() > 6000) return true;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return false;
}

static void direct_task(void *arg)
{
    int last = 0, acc = 0;
    bool down = false, long_sent = false;
    int64_t t_down = 0;
    while (1) {
        int cnt = 0;
        pcnt_unit_get_count(s_pcnt, &cnt);
        int d = cnt - last;
        last = cnt;
        if (abs(cnt) > 8000) { pcnt_unit_clear_count(s_pcnt); last = 0; }
#if CONFIG_NRD_ENC_INVERT
        d = -d;
#endif
        s_cnt[1] += d;
        acc += d;
        const int steps = acc / CONFIG_NRD_ENC_STEPS_PER_DETENT;
        if (steps) { acc -= steps * CONFIG_NRD_ENC_STEPS_PER_DETENT; send(KEY_ENC2_TURN, steps); }
        // Taster (am C5 entprellt): kurz = druecken, ab 600 ms = lang
        const int64_t now = esp_timer_get_time();
        const bool sw = s_rsw;
        if (sw && !down) { down = true; long_sent = false; t_down = now; }
        else if (sw && !long_sent && now - t_down > 600000) { long_sent = true; send(KEY_ENC2_LONG, 1); }
        else if (!sw && down) { down = false; if (!long_sent) send(KEY_ENC2_PRESS, 1); }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

bool keys_init_direct(void)
{
    if (!g_key_q) g_key_q = xQueueCreate(16, sizeof(key_ev_t));
    pcnt_unit_config_t ucfg = { .high_limit = 10000, .low_limit = -10000 };
    if (pcnt_new_unit(&ucfg, &s_pcnt) != ESP_OK) return false;
    pcnt_glitch_filter_config_t filt = { .max_glitch_ns = 1000 };
    pcnt_unit_set_glitch_filter(s_pcnt, &filt);
    pcnt_chan_config_t ca_cfg = { .edge_gpio_num = DIR_CLK, .level_gpio_num = DIR_DT };
    pcnt_chan_config_t cb_cfg = { .edge_gpio_num = DIR_DT, .level_gpio_num = DIR_CLK };
    pcnt_channel_handle_t ca, cb;
    if (pcnt_new_channel(s_pcnt, &ca_cfg, &ca) != ESP_OK || pcnt_new_channel(s_pcnt, &cb_cfg, &cb) != ESP_OK) return false;
    pcnt_channel_set_edge_action(ca, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE);
    pcnt_channel_set_level_action(ca, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    pcnt_channel_set_edge_action(cb, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE);
    pcnt_channel_set_level_action(cb, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    pcnt_unit_enable(s_pcnt);
    pcnt_unit_clear_count(s_pcnt);
    pcnt_unit_start(s_pcnt);
    gpio_pullup_en(DIR_CLK);
    gpio_pullup_en(DIR_DT);
    link_on_key(on_remote_key);
    xTaskCreate(direct_task, "keys_dir", 3072, NULL, 7, NULL);
    s_present = true;
    snprintf(s_mode, sizeof(s_mode), "1 direkt (GP4/GP0)");
    ESP_LOGI(TAG, "Drehgeber direkt: CLK GPIO%d, DT GPIO%d, Taster am C5 (GP7 ueber UART)", DIR_CLK, DIR_DT);
    return true;
}
