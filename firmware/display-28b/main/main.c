// NR_Intercom Bodypack - Display Waveshare ESP32-S3-Touch-LCD-2.8B (Anzeige + Bedienung)
//
// - ST7701S 480 x 640 ueber die RGB-Schnittstelle, Bildspeicher im PSRAM
// - Touch GT911, Oberflaeche in ui.c (laeuft auch als PC-Vorschau, siehe sim/)
// - UART zum ESP32-C5 (Funk + Audio): Stiftleiste TXD (GPIO43) -> C5 GP3, RXD (GPIO44) <- C5 GP2, GND
// - auf der Traegerplatine zusaetzlich: zwei Drehgeber und Ein/Aus-Taste ueber TCA9555 (keys.c)

#include <stdio.h>
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_console.h"
#include "esp_system.h"
#include "soc/rtc_cntl_reg.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board.h"
#include "keys.h"
#include "battery.h"
#include "ui.h"
#include "plat.h"
#include "link.h"

static const char *TAG = "main";
extern volatile int g_draw_ms;

// Flash-Modus ohne BOOT-Taste (fuer NR-Intercom.bat)
static int cmd_download(int argc, char **argv)
{
    printf("Starte in den Flash-Modus (Download) ...\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
    return 0;
}

static int cmd_status(int argc, char **argv)
{
    ui_print_status();
    if (keys_present()) {
        int e1, e2;
        unsigned port;
        keys_raw(&e1, &e2, &port);
        printf("Drehgeber: Rohzaehler 1 = %d, 2 = %d, Eingaenge TCA9555 = 0x%04X\n\n", e1, e2, port);
    }
    return 0;
}

static int cmd_beep(int argc, char **argv)
{
    board_buzzer(true);
    vTaskDelay(pdMS_TO_TICKS(150));
    board_buzzer(false);
    return 0;
}

// Ein Task fuer alles, was die Oberflaeche betrifft: Touch lesen, Tasten, zeichnen
static void ui_task(void *arg)
{
    bool down = false;
    int lx = 0, ly = 0, worst = 0;
    int64_t t_seen = 0, t_sec = 0;
    ui_init();
    while (1) {
        const int64_t t0 = esp_timer_get_time();
        int x = 0, y = 0;
        const int r = board_touch_read(&x, &y);
        if (r == 1) {
            t_seen = t0;
            if (!down) { down = true; lx = x; ly = y; ui_touch(&(touch_ev_t){ TP_DOWN, x, y }); }
            else if (x != lx || y != ly) { lx = x; ly = y; ui_touch(&(touch_ev_t){ TP_MOVE, x, y }); }
        } else if (down && (r == 0 || t0 - t_seen > 150000)) {   // losgelassen (oder der Touch meldet nichts mehr)
            down = false;
            ui_touch(&(touch_ev_t){ TP_UP, lx, ly });
        }
        key_ev_t k;
        while (g_key_q && xQueueReceive(g_key_q, &k, 0) == pdTRUE) ui_key(k.type, k.value);
        ui_step();
        const int ms = (int)((esp_timer_get_time() - t0) / 1000);
        if (ms > worst) worst = ms;
        if (t0 - t_sec > 1000000) { t_sec = t0; g_draw_ms = worst; worst = 0; }
        vTaskDelay(pdMS_TO_TICKS(ms >= 8 ? 1 : 8 - ms));
    }
}

void app_main(void)
{
    // Flash-Modus-Anforderung ('download') ueberlebt einen Reset: sofort loeschen
    REG_CLR_BIT(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    board_early();                                   // dunkel, bis das erste Bild steht
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    plat_count_restart();
    err = board_init();
    if (err != ESP_OK) ESP_LOGE(TAG, "Display-Board nicht bereit (%s) - Konsole bleibt erreichbar", esp_err_to_name(err));
    const bool exp = err == ESP_OK && keys_init();
    if (exp) battery_gauge_init();
    else {
        if (!battery_init()) ESP_LOGW(TAG, "Akku-Messung nicht verfuegbar");
        else if (err == ESP_OK && keys_probe_direct(battery_mv)) {    // Testaufbau: Drehgeber an GP4/GP0
            battery_deinit();
            keys_init_direct();
        }
    }
    if (link_init() != ESP_OK) ESP_LOGW(TAG, "Verbindung zum C5 nicht verfuegbar");
    if (err == ESP_OK) xTaskCreatePinnedToCore(ui_task, "ui", 8192, NULL, 5, NULL, 1);

    // USB-Konsole: "status" zeigt alles (fuer NR-Intercom.bat: lcd status)
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t rc = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    rc.prompt = "nrd> ";
    rc.task_stack_size = 8192;                       // "status" gibt viel aus (Kanaele, Ein-/Ausgaenge, Knoepfe)
    esp_console_dev_usb_serial_jtag_config_t uc = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    if (esp_console_new_repl_usb_serial_jtag(&uc, &rc, &repl) == ESP_OK) {
        esp_console_register_help_command();
        const esp_console_cmd_t st = { .command = "status", .help = "Zustand von Display, Touch, C5-Verbindung und Intercom",
                                       .func = cmd_status };
        esp_console_cmd_register(&st);
        const esp_console_cmd_t dl = { .command = "download", .help = "Flash-Modus (Update ohne BOOT-Taste)",
                                       .func = cmd_download };
        esp_console_cmd_register(&dl);
        const esp_console_cmd_t bp = { .command = "beep", .help = "Summer des Display-Boards kurz einschalten",
                                       .func = cmd_beep };
        esp_console_cmd_register(&bp);
        esp_console_start_repl(repl);
    }

    ESP_LOGI(TAG, "bereit. RAM intern frei %u KB, PSRAM frei %u KB",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
}
