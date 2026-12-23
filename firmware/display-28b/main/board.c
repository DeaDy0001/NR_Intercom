// Waveshare ESP32-S3-Touch-LCD-2.8B: Display (ST7701S, 480 x 640, RGB-Schnittstelle), Touch (GT911),
// Portbaustein TCA9554 und Hintergrundlicht.
//
// Belegung aus dem Schaltplan des Boards (ESP32-S3-Touch-LCD-2.8B.pdf):
//   I2C:      SCL GPIO7, SDA GPIO15  (GT911 0x5D, TCA9554 0x20, dazu IMU QMI8658 und Uhr PCF85063, hier unbenutzt)
//   TCA9554:  P0 LCD-Reset, P1 Touch-Reset, P2 LCD-CS, P3 SD-CS, P4/P5 IMU-INT, P6 RTC-INT, P7 Summer
//   LCD-SPI:  SDA GPIO1, SCK GPIO2 (nur fuer die Einstellbefehle beim Start, 9 Bit, CS ueber den TCA9554)
//   RGB:      HSYNC 38, VSYNC 39, DE 40, PCLK 41
//             B3..B7 = 5, 45, 48, 47, 21   G2..G7 = 14, 13, 12, 11, 10, 9   R3..R7 = 46, 3, 8, 18, 17
//   Licht:    GPIO6 (PWM)      Touch-INT: GPIO16
//
// Einstellbefehle und Zeiten des ST7701S stammen aus dem Waveshare-Beispiel (uebernommen aus den offenen
// Projekten FatihErtugral/esp32s3-waveshare-2.8-touch-lcd und EA7JRS/APRS-LoRa-Plus-Display, beide gleich).

#include <string.h>
#include "board.h"
#include "gfx.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_rom_sys.h"
#include <stdio.h>
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "board";

#if CONFIG_NRD_LCD_DOUBLE_FB
#define NUM_FBS 2
#else
#define NUM_FBS 1
#endif

#define PIN_SCL      7
#define PIN_SDA      15
#define PIN_TP_INT   16
#define PIN_BL       6
#define PIN_LCD_SDA  1
#define PIN_LCD_SCK  2
#define PIN_HSYNC    38
#define PIN_VSYNC    39
#define PIN_DE       40
#define PIN_PCLK     41

#define TCA_ADDR     0x20
#define TCA_LCD_RST  0x01
#define TCA_TP_RST   0x02
#define TCA_LCD_CS   0x04
#define TCA_SD_CS    0x08
#define TCA_BUZZER   0x80

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_tca, s_gt;
static uint8_t s_tca_out = TCA_LCD_RST | TCA_TP_RST | TCA_LCD_CS | TCA_SD_CS;
static esp_lcd_panel_handle_t s_panel;
// Zwei Bildspeicher im PSRAM: einer wird angezeigt, in den anderen wird gezeichnet. Umgeschaltet wird am
// Bildanfang (sonst sieht man beim Rollen halb alte, halb neue Bilder = Streifen).
static uint16_t *s_fbs[2];
static uint16_t *s_fb;                   // der Speicher, in den gerade gezeichnet wird (nicht sichtbar)
static int s_draw = 0;                   // Index von s_fb
static int s_dx0 = DISP_W, s_dy0 = DISP_H, s_dx1 = -1, s_dy1 = -1;   // geaenderter Bereich (Speicher-Koordinaten)
static SemaphoreHandle_t s_vsync;
static bool s_flip;
static bool s_touch_ok;
static int s_tp_w = DISP_W, s_tp_h = DISP_H;
static char s_touch_name[24] = "nicht gefunden";

i2c_master_bus_handle_t board_i2c(void) { return s_bus; }
const char *board_touch_name(void) { return s_touch_name; }

// ---------------------------------------------------------------- TCA9554
static esp_err_t tca_write(uint8_t reg, uint8_t val)
{
    const uint8_t b[2] = { reg, val };
    return i2c_master_transmit(s_tca, b, 2, 50);
}

static void tca_set(uint8_t mask, bool high)
{
    s_tca_out = high ? (s_tca_out | mask) : (s_tca_out & (uint8_t)~mask);
    tca_write(0x01, s_tca_out);
}

void board_buzzer(bool on) { tca_set(TCA_BUZZER, on); }

// ---------------------------------------------------------------- ST7701S einstellen (3-Draht-SPI, 9 Bit)
// Aufbau: <Anzahl Datenbytes>, <Befehl>, <Daten ...>   bzw.   0xFF, <Pause in 10 ms>
static const uint8_t ST7701_INIT[] = {
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x13,
    1, 0xEF, 0x08,
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x10,
    2, 0xC0, 0x4F, 0x00,
    2, 0xC1, 0x10, 0x02,
    2, 0xC2, 0x07, 0x02,
    1, 0xCC, 0x10,
    16, 0xB0, 0x00, 0x10, 0x17, 0x0D, 0x11, 0x06, 0x05, 0x08, 0x07, 0x1F, 0x04, 0x11, 0x0E, 0x29, 0x30, 0x1F,
    16, 0xB1, 0x00, 0x0D, 0x14, 0x0E, 0x11, 0x06, 0x04, 0x08, 0x08, 0x20, 0x05, 0x13, 0x13, 0x26, 0x30, 0x1F,
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x11,
    1, 0xB0, 0x65,
    1, 0xB1, 0x71,
    1, 0xB2, 0x82,
    1, 0xB3, 0x80,
    1, 0xB5, 0x42,
    1, 0xB7, 0x85,
    1, 0xB8, 0x20,
    1, 0xC0, 0x09,
    1, 0xC1, 0x78,
    1, 0xC2, 0x78,
    1, 0xD0, 0x88,
    1, 0xEE, 0x42,
    3, 0xE0, 0x00, 0x00, 0x02,
    11, 0xE1, 0x04, 0xA0, 0x06, 0xA0, 0x05, 0xA0, 0x07, 0xA0, 0x00, 0x44, 0x44,
    12, 0xE2, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    4, 0xE3, 0x00, 0x00, 0x22, 0x22,
    2, 0xE4, 0x44, 0x44,
    16, 0xE5, 0x0C, 0x90, 0xA0, 0xA0, 0x0E, 0x92, 0xA0, 0xA0, 0x08, 0x8C, 0xA0, 0xA0, 0x0A, 0x8E, 0xA0, 0xA0,
    4, 0xE6, 0x00, 0x00, 0x22, 0x22,
    2, 0xE7, 0x44, 0x44,
    16, 0xE8, 0x0D, 0x91, 0xA0, 0xA0, 0x0F, 0x93, 0xA0, 0xA0, 0x09, 0x8D, 0xA0, 0xA0, 0x0B, 0x8F, 0xA0, 0xA0,
    7, 0xEB, 0x00, 0x00, 0xE4, 0xE4, 0x44, 0x00, 0x40,
    1, 0x36, 0x00,
    16, 0xED, 0xFF, 0xF5, 0x47, 0x6F, 0x0B, 0xA1, 0xAB, 0xFF, 0xFF, 0xBA, 0x1A, 0xB0, 0xF6, 0x74, 0x5F, 0xFF,
    6, 0xEF, 0x08, 0x08, 0x08, 0x40, 0x3F, 0x64,
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x00,
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x13,
    2, 0xE6, 0x16, 0x7C,
    2, 0xE8, 0x00, 0x0E,
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x00,
    1, 0x11, 0x00,
    0xFF, 20,
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x13,
    2, 0xE8, 0x00, 0x0C,
    0xFF, 15,
    2, 0xE8, 0x00, 0x00,
    5, 0xFF, 0x77, 0x01, 0x00, 0x00, 0x00,
    1, 0x29, 0x00,
    1, 0x35, 0x00,
    1, 0x11, 0x00,
    0xFF, 20,
    1, 0x29, 0x00,
    1, 0x29, 0x00,
    0xFF, 10,
};

static void spi9(bool data, uint8_t v)
{
    const uint16_t w = (uint16_t)((data ? 0x100 : 0) | v);
    for (int i = 8; i >= 0; i--) {
        gpio_set_level(PIN_LCD_SCK, 0);
        gpio_set_level(PIN_LCD_SDA, (w >> i) & 1);
        esp_rom_delay_us(2);
        gpio_set_level(PIN_LCD_SCK, 1);                 // der ST7701S uebernimmt mit der steigenden Flanke
        esp_rom_delay_us(2);
    }
    gpio_set_level(PIN_LCD_SCK, 0);
}

static void st7701_init(void)
{
    gpio_config_t io = { .pin_bit_mask = BIT64(PIN_LCD_SDA) | BIT64(PIN_LCD_SCK), .mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);
    gpio_set_level(PIN_LCD_SCK, 0);
    tca_set(TCA_LCD_CS, false);
    vTaskDelay(pdMS_TO_TICKS(10));
    for (size_t i = 0; i < sizeof(ST7701_INIT);) {
        const uint8_t n = ST7701_INIT[i++];
        if (n == 0xFF) { vTaskDelay(pdMS_TO_TICKS(ST7701_INIT[i++] * 10)); continue; }
        spi9(false, ST7701_INIT[i++]);
        for (int k = 0; k < n; k++) spi9(true, ST7701_INIT[i++]);
    }
}

// ---------------------------------------------------------------- GT911
static esp_err_t gt_read(uint16_t reg, uint8_t *buf, size_t n)
{
    const uint8_t r[2] = { (uint8_t)(reg >> 8), (uint8_t)reg };
    return i2c_master_transmit_receive(s_gt, r, 2, buf, n, 30);
}

static esp_err_t gt_write8(uint16_t reg, uint8_t v)
{
    const uint8_t b[3] = { (uint8_t)(reg >> 8), (uint8_t)reg, v };
    return i2c_master_transmit(s_gt, b, 3, 30);
}

static void touch_init(void)
{
    // Reset mit INT auf 0: der GT911 nimmt dann die Adresse 0x5D
    gpio_config_t io = { .pin_bit_mask = BIT64(PIN_TP_INT), .mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);
    gpio_set_level(PIN_TP_INT, 0);
    tca_set(TCA_TP_RST, false);
    vTaskDelay(pdMS_TO_TICKS(20));
    tca_set(TCA_TP_RST, true);
    vTaskDelay(pdMS_TO_TICKS(60));
    io.mode = GPIO_MODE_INPUT;
    gpio_config(&io);
    vTaskDelay(pdMS_TO_TICKS(50));
    uint8_t addr = 0x5D;
    if (i2c_master_probe(s_bus, 0x5D, 50) != ESP_OK) {
        if (i2c_master_probe(s_bus, 0x14, 50) == ESP_OK) addr = 0x14;
        else { ESP_LOGW(TAG, "Touch GT911 antwortet nicht (0x5D / 0x14)"); return; }
    }
    const i2c_device_config_t dc = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = addr, .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(s_bus, &dc, &s_gt) != ESP_OK) return;
    uint8_t id[4] = { 0 }, res[4] = { 0 };
    gt_read(0x8140, id, 4);
    if (gt_read(0x8048, res, 4) == ESP_OK) {
        const int w = res[0] | (res[1] << 8), h = res[2] | (res[3] << 8);
        if (w >= 100 && w <= 4096 && h >= 100 && h <= 4096) { s_tp_w = w; s_tp_h = h; }
    }
    for (int i = 0; i < 4; i++) if (id[i] < 0x20 || id[i] > 0x7E) id[i] = 0;
    snprintf(s_touch_name, sizeof(s_touch_name), "GT%.4s %dx%d", (const char *)id, s_tp_w, s_tp_h);
    s_touch_ok = true;
    ESP_LOGI(TAG, "Touch %s an 0x%02X", s_touch_name, addr);
}

// Liefert 1 = beruehrt (x/y gesetzt), 0 = losgelassen, -1 = nichts Neues
int board_touch_read(int *x, int *y)
{
    if (!s_touch_ok) return -1;
    uint8_t st = 0;
    if (gt_read(0x814E, &st, 1) != ESP_OK || !(st & 0x80)) return -1;
    int ret = 0;
    if (st & 0x0F) {
        uint8_t p[6];
        if (gt_read(0x814F, p, sizeof(p)) == ESP_OK) {
            int tx = (p[1] | (p[2] << 8)) * DISP_W / s_tp_w, ty = (p[3] | (p[4] << 8)) * DISP_H / s_tp_h;
#if CONFIG_NRD_TOUCH_SWAP_XY
            const int t = tx * DISP_H / DISP_W; tx = ty * DISP_W / DISP_H; ty = t;
#endif
#if CONFIG_NRD_TOUCH_MIRROR_X
            tx = DISP_W - 1 - tx;
#endif
#if CONFIG_NRD_TOUCH_MIRROR_Y
            ty = DISP_H - 1 - ty;
#endif
            if (s_flip) { tx = DISP_W - 1 - tx; ty = DISP_H - 1 - ty; }
            *x = tx < 0 ? 0 : tx >= DISP_W ? DISP_W - 1 : tx;
            *y = ty < 0 ? 0 : ty >= DISP_H ? DISP_H - 1 : ty;
            ret = 1;
        } else {
            ret = -1;
        }
    }
    gt_write8(0x814E, 0);
    return ret;
}

// ---------------------------------------------------------------- Bild
static void mark(int x0, int y0, int x1, int y1)          // einschliesslich x1/y1
{
    if (x0 < s_dx0) s_dx0 = x0;
    if (y0 < s_dy0) s_dy0 = y0;
    if (x1 > s_dx1) s_dx1 = x1;
    if (y1 > s_dy1) s_dy1 = y1;
}

void display_blit(const uint16_t *src, int stride, int x, int y, int w, int h)
{
    if (!s_fb || w <= 0 || h <= 0) return;
    if (!s_flip) mark(x, y, x + w - 1, y + h - 1);
    else mark(DISP_W - x - w, DISP_H - y - h, DISP_W - 1 - x, DISP_H - 1 - y);
    if (!s_flip) {
        for (int r = 0; r < h; r++) memcpy(s_fb + (y + r) * DISP_W + x, src + r * stride, (size_t)w * 2);
    } else {                                            // um 180 Grad gedreht: Zeilen und Spalten rueckwaerts
        for (int r = 0; r < h; r++) {
            const uint16_t *s = src + r * stride;
            uint16_t *d = s_fb + (DISP_H - 1 - (y + r)) * DISP_W + (DISP_W - 1 - x);
            for (int i = 0; i < w; i++) *d-- = *s++;
        }
    }
}

// Vom Treiber aufgerufen, wenn er mit dem Auslesen eines Bildes fertig ist und den naechsten Speicher waehlt
static bool IRAM_ATTR on_frame(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_data_t *ed, void *ctx)
{
    BaseType_t hp = pdFALSE;
    xSemaphoreGiveFromISR(s_vsync, &hp);
    return hp == pdTRUE;
}

// Fertig gezeichnetes Bild zeigen: am naechsten Bildanfang umschalten, dann den geaenderten Bereich in den
// anderen Speicher uebernehmen, damit beide gleich sind und dort weitergezeichnet werden kann.
void display_present(void)
{
#if !CONFIG_NRD_LCD_DOUBLE_FB
    return;                                        // ein Bildspeicher: es wird direkt in den sichtbaren gezeichnet
#endif
    if (!s_panel || s_dx1 < 0) return;
    esp_lcd_panel_draw_bitmap(s_panel, 0, 0, DISP_W, DISP_H, s_fb);      // Treiber schaltet beim naechsten Bild um
    xSemaphoreTake(s_vsync, 0);                    // alte Meldung verwerfen
    xSemaphoreTake(s_vsync, pdMS_TO_TICKS(60));    // ab jetzt liest er den neuen Speicher
    uint16_t *shown = s_fb, *next = s_fbs[s_draw ^ 1];
    const int w = s_dx1 - s_dx0 + 1;
    for (int y = s_dy0; y <= s_dy1; y++) memcpy(next + y * DISP_W + s_dx0, shown + y * DISP_W + s_dx0, (size_t)w * 2);
    s_draw ^= 1;
    s_fb = next;
    s_dx0 = DISP_W; s_dy0 = DISP_H; s_dx1 = -1; s_dy1 = -1;
}

void board_set_flip(bool flip) { s_flip = flip; }

void board_backlight(int percent)
{
    percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
#if CONFIG_NRD_BL_INVERT
    percent = 100 - percent;
#endif
    // das Auge sieht Helligkeit nicht linear: quadratische Kennlinie, unten mindestens 2 % Tastgrad
    const uint32_t max = (1u << 10) - 1;
    uint32_t duty = percent ? max * 2 / 100 + (uint32_t)percent * (uint32_t)percent * (max * 98 / 100) / 10000u : 0;
    if (duty > max) duty = max;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void board_early(void)
{
#if CONFIG_NRD_BL_INVERT
    gpio_set_level(PIN_BL, 1);
#else
    gpio_set_level(PIN_BL, 0);
#endif
    gpio_set_direction(PIN_BL, GPIO_MODE_OUTPUT);
}

esp_err_t board_init(void)
{
    // I2C
    const i2c_master_bus_config_t bc = { .i2c_port = I2C_NUM_0, .sda_io_num = PIN_SDA, .scl_io_num = PIN_SCL,
                                         .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
                                         .flags.enable_internal_pullup = true };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bc, &s_bus), TAG, "I2C");
    const i2c_device_config_t tc = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = TCA_ADDR, .scl_speed_hz = 400000 };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_bus, &tc, &s_tca), TAG, "TCA9554");
    if (tca_write(0x01, s_tca_out) != ESP_OK) {
        ESP_LOGE(TAG, "Portbaustein TCA9554 (0x20) antwortet nicht - ist das ein ESP32-S3-Touch-LCD-2.8B?");
        return ESP_ERR_NOT_FOUND;
    }
    tca_write(0x03, 0x70);                              // P0..P3 und P7 Ausgang, P4..P6 Eingang (INT-Leitungen)

    // Hintergrundlicht erst nach dem ersten Bild einschalten
    const ledc_timer_config_t lt = { .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT,
                                     .timer_num = LEDC_TIMER_0, .freq_hz = CONFIG_NRD_BL_FREQ_HZ, .clk_cfg = LEDC_AUTO_CLK };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&lt), TAG, "LEDC");
    const ledc_channel_config_t lc = { .gpio_num = PIN_BL, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LEDC_CHANNEL_0,
                                       .timer_sel = LEDC_TIMER_0, .duty = 0 };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&lc), TAG, "LEDC");
    board_backlight(0);

    touch_init();

    // Display: Reset, Einstellbefehle, dann den RGB-Bildausgang starten
    tca_set(TCA_LCD_RST, false);
    vTaskDelay(pdMS_TO_TICKS(10));
    tca_set(TCA_LCD_RST, true);
    vTaskDelay(pdMS_TO_TICKS(120));
    st7701_init();

    const esp_lcd_rgb_panel_config_t pc = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .timings = {
            .pclk_hz = CONFIG_NRD_LCD_PCLK_MHZ * 1000000,
            .h_res = DISP_W, .v_res = DISP_H,
            .hsync_pulse_width = 8, .hsync_back_porch = 10, .hsync_front_porch = 50,
            .vsync_pulse_width = 2, .vsync_back_porch = 18, .vsync_front_porch = 8,
            .flags.pclk_active_neg = 0,
        },
        .data_width = 16,
        .bits_per_pixel = 16,
        .num_fbs = NUM_FBS,
        .bounce_buffer_size_px = CONFIG_NRD_LCD_BOUNCE_LINES * DISP_W,   // Zwischenpuffer im internen RAM, Bild im PSRAM
        .dma_burst_size = 64,
        .hsync_gpio_num = PIN_HSYNC, .vsync_gpio_num = PIN_VSYNC, .de_gpio_num = PIN_DE, .pclk_gpio_num = PIN_PCLK,
        .disp_gpio_num = -1,
        .data_gpio_nums = { 5, 45, 48, 47, 21, 14, 13, 12, 11, 10, 9, 46, 3, 8, 18, 17 },   // B3..B7, G2..G7, R3..R7
        .flags.fb_in_psram = 1,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_rgb_panel(&pc, &s_panel), TAG, "RGB-Panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "RGB-Panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "RGB-Panel");
    tca_set(TCA_LCD_CS, true);                          // CS erst nach dem Start des Bildausgangs loslassen (wie Waveshare)
    void *fb = NULL;
#if CONFIG_NRD_LCD_DOUBLE_FB
    void *fb1 = NULL;
    ESP_RETURN_ON_ERROR(esp_lcd_rgb_panel_get_frame_buffer(s_panel, 2, &fb, &fb1), TAG, "Bildspeicher");
    s_fbs[0] = fb;
    s_fbs[1] = fb1;
    memset(s_fbs[1], 0, DISP_W * DISP_H * 2);
    s_draw = 1;                                   // angezeigt wird zuerst Speicher 0
#else
    ESP_RETURN_ON_ERROR(esp_lcd_rgb_panel_get_frame_buffer(s_panel, 1, &fb), TAG, "Bildspeicher");
    s_fbs[0] = fb;
    s_draw = 0;
#endif
    memset(s_fbs[0], 0, DISP_W * DISP_H * 2);
    s_fb = s_fbs[s_draw];
    s_vsync = xSemaphoreCreateBinary();
    const esp_lcd_rgb_panel_event_callbacks_t cbs = { .on_frame_buf_complete = on_frame };
    ESP_RETURN_ON_ERROR(esp_lcd_rgb_panel_register_event_callbacks(s_panel, &cbs, NULL), TAG, "Bild-Meldung");
    ESP_LOGI(TAG, "Display ST7701S 480x640, Pixeltakt %d MHz, %d Bildspeicher im PSRAM, Zwischenpuffer 2 x %d Zeilen",
             CONFIG_NRD_LCD_PCLK_MHZ, NUM_FBS, CONFIG_NRD_LCD_BOUNCE_LINES);
    return ESP_OK;
}
