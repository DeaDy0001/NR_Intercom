#include "buttons.h"
#include "audio.h"
#include "settings.h"
#include "com.h"
#include "keymap.h"
#include "hw.h"
#include "power.h"
#include "net.h"
#include "led.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "buttons";

static const int s_pins[4] = {
    CONFIG_NRB_PIN_BTN1, CONFIG_NRB_PIN_BTN2, CONFIG_NRB_PIN_BTN3, CONFIG_NRB_PIN_BTN4,
};

void link_send_key(bool down);     // link.c: Drehgeber-Taster an das Display melden
#if CONFIG_NRB_PIN_ENC_SW >= 0 && CONFIG_NRB_PIN_ENC_SW == CONFIG_NRB_PIN_LED
#error "Drehgeber-Taster und LED auf demselben Pin"
#endif

// Eine Taste macht nur, was am Display (Bereich "Buttons") darauf gelegt wurde: ein Direkt-Knopf (hat Vorrang) oder
// Kanaele, in die sie spricht. Eine unbelegte Taste macht nichts.
static void on_press(int idx)
{
    if (power_is_off()) return;
    if (!com_key(idx + 1, true)) keymap_press(idx + 1, true);
}

static void on_release(int idx)
{
    com_key(idx + 1, false);
    keymap_press(idx + 1, false);                          // tut nichts, wenn die Taste gerade keine Kanaele offen hat
}

// Traegerplatine: LED je Taste. Ruhe = gedimmte Statusfarbe, gedrueckt = weiss, rot = diese Taste spricht
static void update_chain(uint32_t tick, int keys)
{
    static const uint8_t WARN[3] = { 10, 6, 0 }, IDLE[3] = { 0, 5, 6 }, RED[3] = { 60, 0, 0 }, WHITE[3] = { 40, 40, 40 };
    uint8_t c[4][3] = { 0 };
    if (power_is_off()) { led_chain_set(c); return; }
    const bool nowifi = !net_is_connected() && g_set.mode == MODE_RTP;
    for (int i = 0; i < 4; i++) {
        const uint8_t *s = nowifi ? WARN : IDLE;
        if (nowifi && (tick / 100) % 2) s = (const uint8_t[3]){ 0, 0, 0 };
        if (keymap_active(i + 1) || com_key_active(i + 1)) s = RED;
        else if (keys >> i & 1) s = WHITE;
        for (int k = 0; k < 3; k++) c[i][k] = s[k];
    }
    led_chain_set(c);
}

static void update_led(uint32_t tick)
{
    if (power_is_off()) { led_set(0, 0, 0); return; }
    if (!net_is_connected() && g_set.mode == MODE_RTP) {
        bool on = (tick / 50) % 2;                 // gelb blinkend: kein WLAN
        led_set(on ? 20 : 0, on ? 12 : 0, 0);
    } else if (g_talk && g_set.mode == MODE_RTP) {
        led_set(40, 0, 0);                         // rot: Talk
    } else {
        switch (g_set.mode) {
        case MODE_LOOP: led_set(0, 15, 0); break;  // gruen
        case MODE_TONE: led_set(0, 0, 20); break;  // blau
        case MODE_RTP:  led_set(0, 12, 12); break; // tuerkis
        default:        led_set(3, 3, 3); break;   // schwach weiss
        }
    }
}

static void buttons_task(void *arg)
{
    uint8_t hist[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    bool pressed[4] = { false };
    uint8_t enc_hist = 0xFF;
    bool enc_down = false;
    uint32_t tick = 0;
    const bool board = hw_is_board();
    int keys = 0;                                          // Traegerplatine: Bit 0..3 gedrueckt
    while (1) {
        if (board) {
            const int k = hw_keys();
            if (k >= 0) keys = k;                          // Lesefehler: alten Stand behalten
        }
        for (int i = 0; i < 4; i++) {
            const int level = board ? !(keys >> i & 1) : gpio_get_level(s_pins[i]) & 1;
            hist[i] = (hist[i] << 1) | level;
            if (!pressed[i] && (hist[i] & 0x0F) == 0x00) {        // 4x hintereinander gedrueckt
                pressed[i] = true;
                on_press(i);
            } else if (pressed[i] && (hist[i] & 0x0F) == 0x0F) {  // 4x hintereinander losgelassen
                pressed[i] = false;
                on_release(i);
            }
        }
#if CONFIG_NRB_PIN_ENC_SW >= 0
        // Taster des Drehgebers am Display (Testaufbau: am Display ist kein Pin dafuer frei)
        enc_hist = board ? 0xFF : (enc_hist << 1) | (gpio_get_level(CONFIG_NRB_PIN_ENC_SW) & 1);   // Platine: GP7 = LEDs
        if (!enc_down && (enc_hist & 0x0F) == 0x00) { enc_down = true; link_send_key(true); }
        else if (enc_down && (enc_hist & 0x0F) == 0x0F) { enc_down = false; link_send_key(false); }
#endif
        if (tick % 4 == 0) update_led(tick);
        if (board && tick % 4 == 2) update_chain(tick, keys);
        tick++;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

esp_err_t buttons_init(void)
{
    if (hw_is_board()) {
        if (led_chain_init(CONFIG_NRB_PIN_LED_CHAIN) != ESP_OK) ESP_LOGW(TAG, "Tasten-LEDs nicht verfuegbar");
        xTaskCreate(buttons_task, "buttons", 3072, NULL, 6, NULL);
        ESP_LOGI(TAG, "Tasten ueber U10, LEDs an GPIO %d", CONFIG_NRB_PIN_LED_CHAIN);
        return ESP_OK;
    }
    uint64_t mask = 0;
    for (int i = 0; i < 4; i++) mask |= 1ULL << s_pins[i];
#if CONFIG_NRB_PIN_ENC_SW >= 0
    mask |= 1ULL << CONFIG_NRB_PIN_ENC_SW;
#endif
    gpio_config_t io = {
        .pin_bit_mask = mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    xTaskCreate(buttons_task, "buttons", 3072, NULL, 6, NULL);
    ESP_LOGI(TAG, "Tasten auf GPIO %d, %d, %d, %d", s_pins[0], s_pins[1], s_pins[2], s_pins[3]);
    return ESP_OK;
}
