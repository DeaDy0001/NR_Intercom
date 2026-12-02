#include "keys.h"
#include "board.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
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

bool keys_present(void) { return s_present; }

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
    read_port(&last);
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
            if (down && !was) { t_down[b] = now; is_long[b] = false; }
            else if (down && !is_long[b] && now - t_down[b] > 600000) { is_long[b] = true; send(T_LONG[b], 1); }
            else if (!down && was && !is_long[b] && now - t_down[b] > 25000) send(T_PRESS[b], 1);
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
    ESP_LOGI(TAG, "Drehgeber: TCA9555 an 0x%02X, INT an GPIO%d", addr, CONFIG_NRD_EXP_INT_GPIO);
    return true;
}
