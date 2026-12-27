// NR_Intercom Bodypack - ESP32-C5 (Funk + Audio), Test-Firmware Phase 1
//
// - laeuft auf der Traegerplatine (TLV320AIC3204, ESP32-C5 = I2S-Master) und im Testaufbau
//   (WM8960-Board = I2S-Master), Erkennung beim Start in hw.c, 48 kHz
// - Modi: loop (Mic -> Kopfhoerer), tone (1 kHz), rtp (Opus oder L16 ueber WLAN)
// - WLAN 5 GHz, Stromsparen aus, Roaming (roam.c, 802.11r)
// - Funk-Messung (nettest) gegen tools/udp_echo.py
// - Bedienung ueber USB-Konsole (help) und 4 Tasten

#include "nvs_flash.h"
#include "soc/lp_aon_reg.h"
#include "esp_log.h"
#include "esp_console.h"
#include "esp_system.h"
#include "driver/i2c_master.h"
#include "sdkconfig.h"
#include "settings.h"
#include "wm8960.h"
#include "hw.h"
#include "codec.h"
#include "audio.h"
#include "net.h"
#include "rtp.h"
#include "buttons.h"
#include "keymap.h"
#include "led.h"
#include "link.h"
#include "com.h"
#include "ota.h"

static const char *TAG = "main";

void console_cmds_register(void);
i2c_master_bus_handle_t g_i2c_bus;

// Neustarts zaehlen: bleibt bei einem Reset erhalten, nur beim Einschalten beginnt es neu
static RTC_NOINIT_ATTR struct { uint32_t magic, n; } s_starts;
uint32_t g_restarts;

// Start nur fuer ein Update ueber WLAN: Ton, Intercom, Tasten und Konsole bleiben aus, damit genug RAM frei ist (ota.c)
static void update_mode(void)
{
    ESP_LOGW(TAG, "Update-Modus: nur WLAN und Display-Verbindung");
    led_set(0, 0, 40);
    if (link_init() != ESP_OK) ESP_LOGW(TAG, "Display-Verbindung (UART) nicht verfuegbar");
    if (net_init() != ESP_OK || ota_init() != ESP_OK) {
        ESP_LOGE(TAG, "Update-Modus nicht moeglich, starte normal");
        esp_restart();
    }
}

void app_main(void)
{
    // Flash-Modus-Anforderung ('download') ueberlebt einen Reset: sofort loeschen, sonst startet der C5
    // nach dem naechsten Reset wieder in den Flash-Modus statt ins Programm
    REG_SET_FIELD(LP_AON_SYS_CFG_REG, LP_AON_FORCE_DOWNLOAD_BOOT, 0);
    if (s_starts.magic != 0x4E525354 || esp_reset_reason() == ESP_RST_POWERON) { s_starts.magic = 0x4E525354; s_starts.n = 0; }
    else s_starts.n++;
    g_restarts = s_starts.n;
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    settings_load();
    const bool update = ota_mode_begin();

    if (led_init(CONFIG_NRB_PIN_LED) == ESP_OK) led_set(10, 10, 10);

    // Der I2C-Treiber meldet jedes NACK dreizeilig; wm8960.c meldet selbst, was endgueltig scheitert
    esp_log_level_set("i2c.master", ESP_LOG_NONE);
    wm8960_i2c_recover(CONFIG_NRB_PIN_I2C_SDA, CONFIG_NRB_PIN_I2C_SCL);
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_NRB_PIN_I2C_SDA,
        .scl_io_num = CONFIG_NRB_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus));
    g_i2c_bus = bus;

    hw_init(bus);                                   // erkennt Traegerplatine oder Testaufbau
    if (update) { update_mode(); return; }
    if (hw_is_board()) {
        ESP_ERROR_CHECK(audio_init());              // zuerst der I2S-Takt: die PLL des Codecs haengt daran
        if (codec_init(bus) != ESP_OK) ESP_LOGE(TAG, "Codec U9 nicht bereit, Analogversorgung aus. 'platine' zeigt Details");
    } else {
        if (codec_init(bus) != ESP_OK) {
            ESP_LOGE(TAG, "WM8960 fehlt: Verkabelung SDA=GPIO%d / SCL=GPIO%d / 3V3 / GND pruefen, dann 'codec' eingeben",
                     CONFIG_NRB_PIN_I2C_SDA, CONFIG_NRB_PIN_I2C_SCL);
        }
        ESP_ERROR_CHECK(audio_init());
    }
    ESP_ERROR_CHECK(net_init());
    ESP_ERROR_CHECK(rtp_init());
    if (ota_init() != ESP_OK) ESP_LOGW(TAG, "Update ueber WLAN nicht verfuegbar");
    net_roam_start();                               // im Update-Modus nicht: dort stoert jede Luecke die Uebertragung
    keymap_init();
    if (com_init() != ESP_OK) ESP_LOGW(TAG, "Intercom-Client nicht gestartet");
    ESP_ERROR_CHECK(buttons_init());                      // nach com_init: die Tasten fragen dort ihre Belegung ab
    if (link_init() != ESP_OK) ESP_LOGW(TAG, "Display-Verbindung (UART) nicht verfuegbar");

    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_cfg = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_cfg.prompt = "nrb> ";
    esp_console_dev_usb_serial_jtag_config_t usj_cfg = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&usj_cfg, &repl_cfg, &repl));
    esp_console_register_help_command();
    console_cmds_register();
    ESP_ERROR_CHECK(esp_console_start_repl(repl));

    ESP_LOGI(TAG, "Letzter Start: %s, %lu Neustarts seit dem Einschalten", hw_reset_text(), (unsigned long)g_restarts);
    ESP_LOGI(TAG, "bereit. Freier RAM: %u Byte (minimal %u). 'help' fuer Befehle, 'status' fuer den Zustand.",
             (unsigned)esp_get_free_heap_size(), (unsigned)esp_get_minimum_free_heap_size());
}
