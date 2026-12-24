#include "power.h"
#include "hw.h"
#include "codec.h"
#include "com.h"
#include "net.h"
#include "led.h"
#include "rtp.h"
#include "audio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "power";
static volatile int s_state = 1;
static TaskHandle_t s_task;

int power_state(void) { return s_state; }

static void power_task(void *arg)
{
    ESP_LOGW(TAG, "aus: Ton, Funk und Tasten abschalten");
    g_talk = false;
    codec_mute(true);
    hw_headphone(false);
    com_stop(1500);                                  // am Server abmelden, solange das WLAN noch steht
    net_stop();
    if (hw_p48_on()) hw_p48(false);
    hw_codec_reset(true);
    hw_analog(false);
    hw_hold_reset(false);                            // Taste 12 s halten wuerde das Geraet sonst wieder starten
    while (1) {
        if (s_state == 3) {
            hw_charger_t c;
            hw_charger(&c);
            if (c.ok && !c.power_good && hw_power_off() == ESP_OK) {
                vTaskDelay(pdMS_TO_TICKS(2500));     // ab hier ist im Akkubetrieb der Strom weg
                ESP_LOGW(TAG, "noch an: Akku wieder verbinden");   // USB kam genau in diesem Moment dazu
                hw_battery_connect();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void power_request(int v)
{
    if (v == 1) { hw_power_off(); return; }
    if (v == 0) {
        if (s_state > 1) { ESP_LOGW(TAG, "einschalten"); esp_restart(); }
        return;
    }
    if (v > s_state && v <= 3) s_state = v;
    if (s_state > 1 && !s_task && xTaskCreate(power_task, "power", 3072, NULL, 5, &s_task) != pdPASS) {
        s_task = NULL;
        s_state = 1;                                 // zu wenig RAM: das Display fragt jede Sekunde noch einmal
    }
}
