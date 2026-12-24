// Verbindung der Oberflaeche (ui.c) zum ESP32-S3
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "board.h"
#include "keys.h"
#include "nvs.h"
#include "esp_timer.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_attr.h"

volatile int g_draw_ms;          // laengster Durchlauf der Oberflaeche in der letzten Sekunde (main.c)

int64_t plat_now_us(void) { return esp_timer_get_time(); }

void plat_settings_load(ui_settings_t *s)
{
    nvs_handle_t h;
    if (nvs_open("nrd28", NVS_READONLY, &h) != ESP_OK) return;
    uint8_t v;
    if (nvs_get_u8(h, "bright", &v) == ESP_OK) s->brightness = v;
    if (nvs_get_u8(h, "flip", &v) == ESP_OK) s->flip = v;
    if (nvs_get_u8(h, "dim", &v) == ESP_OK) s->dim = v;
    if (nvs_get_u8(h, "intro", &v) == ESP_OK) s->intro = v;
    nvs_close(h);
}

void plat_settings_save(const ui_settings_t *s)
{
    nvs_handle_t h;
    if (nvs_open("nrd28", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "bright", (uint8_t)s->brightness);
    nvs_set_u8(h, "flip", s->flip);
    nvs_set_u8(h, "dim", (uint8_t)s->dim);
    nvs_set_u8(h, "intro", s->intro);
    nvs_commit(h);
    nvs_close(h);
}

void plat_backlight(int percent) { board_backlight(percent); }
void plat_flip(bool flip) { board_set_flip(flip); }
const char *plat_version(void) { return esp_app_get_description()->version; }

const char *plat_build(void)
{
    static char b[40];
    const esp_app_desc_t *d = esp_app_get_description();
    snprintf(b, sizeof(b), "%s %s", d->date, d->time);
    return b;
}

// Zaehlt Neustarts in einem Speicher, der einen Reset uebersteht (nicht das Abschalten)
static RTC_NOINIT_ATTR uint32_t s_rst_magic, s_rst_count;

#define RST_WANTED 0x4E52454Eu
static bool s_wanted;

void plat_restart(void)
{
    s_rst_magic = RST_WANTED;
    vTaskDelay(pdMS_TO_TICKS(60));                       // die letzte Zeile an den C5 noch hinausschicken
    esp_restart();
}

void plat_count_restart(void)
{
    s_wanted = s_rst_magic == RST_WANTED;
    if (s_wanted || esp_reset_reason() == ESP_RST_POWERON || s_rst_magic != 0x4E523238) { s_rst_magic = 0x4E523238; s_rst_count = 0; }
    else s_rst_count++;
}

static const char *reset_text(void)
{
    if (s_wanted) return "eingeschaltet";
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "eingeschaltet";
    case ESP_RST_BROWNOUT: return "Unterspannung";
    case ESP_RST_PANIC:    return "Absturz";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "Watchdog";
    case ESP_RST_SW:       return "Firmware";
    case ESP_RST_USB:      return "USB";
    default:               return "Reset";
    }
}

void plat_info(plat_info_t *o)
{
    memset(o, 0, sizeof(*o));
    o->ram_int_kb = (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    o->ram_ps_kb = (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    snprintf(o->touch, sizeof(o->touch), "%s", board_touch_name());
    o->expander = keys_present() && keys_mode()[0] == 'T';
    snprintf(o->keys, sizeof(o->keys), "%s", keys_mode());
    snprintf(o->reset, sizeof(o->reset), "%s", reset_text());
    o->restarts = (int)s_rst_count;
    o->draw_ms = g_draw_ms;
}
